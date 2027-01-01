// CLASH BAR, CLASH CAMERA and CLASH SHOCKWAVE (SETTINGS, both games).
//
// When two officers strike at the same moment (both blows of the kind that can, less than 200 apart and facing each other, or both in a Musou attack), the game locks their weapons
// (XL 0x1BB3C0, Empires 0x1B90C0): both get motion 0x6D, which is 179 steps long in every style, and each other's record at +0x1C0. Meanwhile each press of the attack button counts one at
// +0x1A8. At the end whoever has more has won (motion 0x6E, 35 to 40 steps); the other has lost (0x6F, 86 steps) and his Musou gauge is empty. With as many as the other both have lost, and
// somebody with the item that wins every clash (bit 28 at +0x200) is never beaten.
//
//   CLASH BAR        Dynasty Warriors 6 shows a slim bar in the middle, a little below the two: the player's part from the left, the other's from the right, a mark in the middle, and no words
//                    (its manual has a picture, page 21). This game has such a bar for the strength of the two armies, at the top right: the same pieces and colours here, longer.
//   CLASH CAMERA     dw4ce_camera.cpp
//   CLASH SHOCKWAVE  the blast this game makes where two Musou attacks have met (XL 0x12CE70: kind 0x25 of its blasts, a ring that grows by 30 in each of 29 steps and throws everybody over once who
//                    is not on the side of its maker), without its damage. There it makes people dizzy; here it throws them back, with the numbers of the blast of a bomb (kind 2). Whoever wins
//                    sends it. Nobody has won: both do.
#include "dw4ce_clash.hpp"
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace dw4ce::clash {

using namespace ps2;

namespace {
constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kMotion = 0x40, kTime = 0x44, kData = 0x58, kOther = 0x1C0, kPresses = 0x1A8, kGifts = 0x200;  // of a person
constexpr std::uint32_t kLocked = 0x6D, kWon = 0x6E, kLost = 0x6F, kWinsAlways = 0x10000000;
constexpr std::uint32_t kAnswers = 7, kWaits = 0x30;  // of a member: what the computer does in a clash, and how long it still waits
constexpr std::uint32_t kPlaying = 0, kView = 0xD;  // of a player's record: who he is, and his part of the screen
constexpr std::uint32_t kBlast = 0x25, kBlastSize = 0xA0, kBlastNext = 0x2800, kBlastRow = 0x40, kBlastAttack = 0x60, kBlastHit = 0x80, kPower = 0xB, kThrows = 0xF, kThrowsEnd = 0x16, kBomb = 2, kRowSize = 0x30;
constexpr int kPushes = 6;  // the blast goes out so many steps after the winner has begun to push the other away

struct Of {
    std::uint32_t camera;   // (player's record): moves his camera
    std::uint32_t begins;   // (record, record): whether their blows lock
    std::uint32_t blast;    // (place, angles, whose, kind, side)
    std::uint32_t side;     // (who)
    std::uint32_t step;     // what kind of battle, and what the game does in this step
    std::uint32_t players;  // the players' records
    std::uint32_t player_size;
    std::uint32_t rank;     // (who): below 5 those whose weapons can lock
};
constexpr Of kXl{0x1E1810, 0x1BB3C0, 0x1E4770, 0x1C8C30, 0x3626F0, 0x55B850, 0x230, 0x1C8B00}, kEmpires{0x1DF440, 0x1B90C0, 0x1E25B0, 0x1C6850, 0x3C8130, 0x5E38E0, 0x20, 0x1C66C0};
const Of &of() { return running() == Game::Empires ? kEmpires : kXl; }

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void stf(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }
bool logs() {
    static const bool on = std::getenv("DW4_CLASH_LOG") != nullptr;
    return on;
}
unsigned long long now() { return static_cast<unsigned long long>(frame_count()); }

struct Clash {
    bool going = false, waited = false;
    std::uint64_t seen = 0;            // the picture of its last step
    std::uint32_t who = 0, other = 0;  // characters
    int mine = 0, his = 0, ends = 0;   // presses; and how many the other will have at the end, if that is known
    bool i_always = false, he_always = false;
    int result = 0;                    // behind it: 1 won, -1 lost
    int steps = 0, after = 0;          // since it began, and since it was over
    float shown = 0;                   // where the bar stands, -1 to 1
    std::uint32_t pushes = 0;          // who sends the blast: bit 0 the player, bit 1 the other
} g_clash[2];

std::uint32_t number_of(std::uint32_t record) {
    const std::uint32_t first = ld32(here().characters), n = (record - first) / here().character_size;
    return record >= first && n < ld32(here().characters + 4) && character(n) == record ? n : kNobody;
}
bool locked(std::uint32_t man) { return ld16(man + kMotion) == kLocked && number_of(ld32(man + kOther)) != kNobody; }

// Who is thrown as by a bomb (motion 0x69) knocks over whoever he flies into, and takes up to a quarter of their life: the motion has a blow of its own. The shockwave is to take nothing, so
// those it has thrown fly through the others for a while
constexpr std::uint32_t kBody = 0x10080000;  // the kind of such a blow
constexpr std::uint64_t kFlies = 90, kGrows = 40;  // pictures
struct Wave {
    std::uint32_t attack = 0;
    std::uint64_t at = 0;
} g_waves[2];                                // the last blasts of ours
std::array<std::uint64_t, 1024> g_thrown{};  // when they met whom

// The game's own blast around the two, made by the winner: with his side, so that his own people stand
void blast(const Cpu &c, std::uint32_t maker, std::uint32_t other) {
    const std::uint32_t a = character(maker), b = character(other), pool = here().effects, at = pool + (ld32(pool + kBlastNext) & 63) * kBlastSize;
    Guest side(c);
    side.arg(0, maker);
    const std::uint32_t whose = side.call(of().side);
    Guest g(c);
    for (std::uint32_t i = 0; i < 12; i += 4) stf(g.scratch + i, (ldf(a + i) + ldf(b + i)) / 2), st32(g.scratch + 16 + i, 0);
    st32(g.scratch + 12, 0x3F800000), st32(g.scratch + 28, 0);
    g.arg(0, g.scratch), g.arg(1, g.scratch + 16), g.arg(2, maker), g.arg(3, kBlast), g.arg(4, whose);
    g.call(of().blast);
    // its own copy of the attack: it takes nothing, and throws people back as a bomb does (on their feet, and in the air)
    st8(at + kBlastAttack + kPower, 0);
    const std::uint32_t bomb = ld32(at + kBlastRow) - (kBlast - kBomb) * kRowSize;
    for (std::uint32_t i = kThrows; i < kThrowsEnd; ++i) st8(at + kBlastAttack + i, ld8(bomb + i));
    g_waves[1] = std::exchange(g_waves[0], Wave{at + kBlastAttack, frame_count()});
    // the two are in the middle of their own motions, which the game has for this
    for (const std::uint32_t who : {maker, other})
        if (who < 256) st32(at + kBlastHit + who / 32 * 4, ld32(at + kBlastHit + who / 32 * 4) | 1u << who % 32);
    std::fprintf(stderr, "[clash] frame %llu: a shockwave from %u, side %u, at %.0f %.0f %.0f\n", now(), maker, whose, ldf(at + 0x20), ldf(at + 0x24), ldf(at + 0x28));
}

// DW4_CLASH=<frame>[:<another>...]: at that frame the nearest enemy officer or captain stands before the first player, both strike, and the game is asked whether that locks their weapons (tests)
void forced(const Cpu &c) {
    static const char *spec = std::getenv("DW4_CLASH");
    static const char *next = spec;
    // DW4_CLASH_NEAR=<frame>: at that frame the player is put beside the nearest enemy squad with an officer (people far away are on no field, only their squads are)
    static std::uint64_t near = std::getenv("DW4_CLASH_NEAR") ? std::strtoull(std::getenv("DW4_CLASH_NEAR"), nullptr, 10) : 0;
    if (near && frame_count() >= near) {
        const std::uint32_t man = character(0), mine = ld32(ld32(here().players)), side = mine ? ld8(mine + 0x4E) : 4;
        float least = 1e9f, x = 0, z = 0;
        static const int skip = std::getenv("DW4_CLASH_SKIP") ? std::atoi(std::getenv("DW4_CLASH_SKIP")) : 0;  // not the nearest
        std::uint32_t found = 0;
        for (int n = 0; n <= skip; ++n) {
            const float last = n ? least : -1;
            least = 1e9f;
            for (std::uint32_t i = 0; i < kSquadCount; ++i) {
                const std::uint32_t s = here().squads + i * kSquadSize;
                const float far = std::hypot(ldf(s + 0x10) - ldf(man), ldf(s + 0x14) - ldf(man + 8));
                if (!ld8(s + 0x50) || !ld32(s) || ld8(s + 0x4E) == side || ld8(s + 0x4E) > 3 || ld8(s + 0x54) >= 5 || far >= least || far <= last) continue;
                least = far, x = ldf(s + 0x10), z = ldf(s + 0x14), found = i;
            }
        }
        if (least < 1e9f)
            for (const std::uint32_t o : {0x00u, 0x10u, 0x90u}) stf(man + o, x + 500), stf(man + o + 8, z);
        std::fprintf(stderr, "[clash] frame %llu: squad %u with an officer, %.0f away\n", now(), found, least), near = 0;
    }
    if (!next) return;
    char *end = nullptr;
    if (std::strtoull(next, &end, 10) > frame_count()) return;
    const std::uint32_t man = character(0), mine = ld32(ld32(here().players)), side = mine ? ld8(mine + 0x4E) : 4;
    static const bool other_player = std::getenv("DW4_CLASH_TWO") != nullptr;  // with the second player instead
    std::uint32_t best = kNobody;
    float least = 1e9f;
    for (std::uint32_t i = 1; i < people(); ++i) {
        const std::uint32_t e = character(i), squad = ld32(member_record(i));
        const float far = std::hypot(ldf(e) - ldf(man), ldf(e + 8) - ldf(man + 8));
        static const bool anybody = std::getenv("DW4_CLASH_ANY") != nullptr;  // in a duel nobody has a squad
        if (ps2::ld8_wide(e + 0x1AE) != i || !anybody && (!is_squad(squad) || ld8(squad + 0x4E) == side || ld8(squad + 0x4E) > 3) || static_cast<std::int16_t>(ld16(e + 0x1DE)) <= 0 || ps2::ld8_wide(e + 0x1AF) != kNobody || far >= least) continue;
        Guest rank(c);
        rank.arg(0, i);
        if (rank.call(of().rank) >= 5) continue;
        least = far, best = i;
    }
    if (other_player) best = ld8(of().players + of().player_size), least = 0;
    const std::uint32_t e = best == kNobody ? 0 : character(best);
    if (!e || ld16(e + kMotion) > 10 || (ld16(man + kMotion) > 10 && ld16(man + kMotion) < 150)) return;  // both on their feet: later
    next = *end == ':' ? end + 1 : nullptr;
    const float way = ldf(man + 0x84);
    for (const std::uint32_t o : {0x00u, 0x10u, 0x90u}) stf(e + o, ldf(man) + 120 * std::sin(way)), stf(e + o + 8, ldf(man + 8) + 120 * std::cos(way)), stf(e + o + 4, ldf(man + o + 4));
    stf(e + 0x84, std::remainder(way + 3.14159265f, 6.2831853f));
    Guest g(c);
    for (std::uint32_t i = 0; i < 32; i += 4) st32(g.scratch + i, 0);
    st32(g.scratch + 4, 2), st8(g.scratch + 0xD, 255);  // a blow that can lock, out the whole time
    const std::uint32_t rows[2] = {ld32(man + 0x60), ld32(e + 0x60)};
    for (const std::uint32_t m : {man, e}) st16(m + kMotion, 0x96), stf(m + kTime, 1), st32(m + 0x60, g.scratch);
    g.arg(0, man), g.arg(1, e);
    const std::uint32_t yes = g.call(of().begins);
    for (int i = 0; i < 2; ++i)
        if (const std::uint32_t m = i ? e : man; ld32(m + 0x60) == g.scratch) st32(m + 0x60, rows[i]);
    std::fprintf(stderr, "[clash] frame %llu: the player and %u (person %u, %.0f away) strike: %s\n", now(), best, ld32(e + 0x19C), least, yes && locked(man) ? "locked" : "no clash");
    if (!locked(man)) std::fprintf(stderr, "[clash] they say %u; motions %X %X, flags %08X %08X, kinds %u %u, heights %.0f %.0f, pc %X\n", yes, ld16(man + kMotion), ld16(e + kMotion), ld32(ld32(man + 0x5C)), ld32(ld32(e + 0x5C)), ld32(man + 0x38), ld32(e + 0x38), ldf(man + 4), ldf(e + 4), g.w.pc);
}

// DW4_CLASH_GUESTS=<how many> (tests): so many of the nearest officers and riders on the field stand around the two before the blast, and what it did to everybody near is told
void guests(const Cpu &c, std::uint32_t man, int after) {
    static const int wanted = std::getenv("DW4_CLASH_GUESTS") ? std::atoi(std::getenv("DW4_CLASH_GUESTS")) : 0;
    static std::array<int, 1024> life{};
    if (!wanted || after != 1 && after != kPushes - 1 && after != 24) return;
    int placed = 0;
    for (std::uint32_t i = 1; i < std::min(people(), 1024u); ++i) {
        const std::uint32_t e = character(i), other = ps2::ld8_wide(e + 0x1AF);
        if (e == man || ps2::ld8_wide(e + 0x1AE) != i || ld16(e + kMotion) == kLost || ld16(e + kMotion) == kWon) continue;
        Guest g(c);
        g.arg(0, i);
        const std::uint32_t rank = g.call(of().rank);
        const float far = std::hypot(ldf(e) - ldf(man), ldf(e + 8) - ldf(man + 8));
        if (after == 1 && placed < wanted && (rank < 5 || other != kNobody)) {
            const float a = 0.9f * static_cast<float>(placed++), x = ldf(man) + 260 * std::sin(a), z = ldf(man + 8) + 260 * std::cos(a);
            for (const std::uint32_t who : {i, other})
                if (who != kNobody && who < people())
                    for (const std::uint32_t o : {0x00u, 0x10u, 0x90u}) stf(character(who) + o, x), stf(character(who) + o + 8, z), stf(character(who) + o + 4, ldf(man + o + 4));
        }
        if (after == kPushes - 1) life[i] = ld16(e + 0x1DE);
        if (after == 24 && far < 900) {
            Guest s(c);
            s.arg(0, i);
            std::fprintf(stderr, "[guest] %llu: %u, side %u, rank %u, %s %u, %.0f away, motion %X, life %d, before %d\n", now(), i, s.call(of().side), rank, other == kNobody ? "on foot" : "with", other, far, ld16(e + kMotion), ld16(e + 0x1DE) >> 4, life[i] >> 4);
        }
    }
}

// One step of the game for a player
void step(const Cpu &c, std::uint32_t player, std::uint32_t who) {
    Clash &k = g_clash[player];
    const std::uint32_t man = character(who);
    if (k.seen && (k.seen + 8 < frame_count() || k.seen > frame_count() || k.who != who)) k = {};
    const auto moves_to = [&k](float to) { k.shown = std::fabs(to - k.shown) < 0.004f ? to : k.shown + (to - k.shown) * 0.2f; };
    if (locked(man)) {
        const std::uint32_t him = ld32(man + kOther);
        if (!k.going) {
            k = {};
            std::fprintf(stderr, "[clash] frame %llu: player %u (%u) and %u have locked weapons, %u steps\n", now(), player + 1, who, number_of(him), ld32(ld32(man + kData) + 4));
        }
        k.going = true, k.seen = frame_count(), k.who = who, k.other = number_of(him), ++k.steps;
        k.mine = static_cast<std::int16_t>(ld16(man + kPresses)), k.his = static_cast<std::int16_t>(ld16(him + kPresses));
        k.i_always = ld32(man + kGifts) & kWinsAlways, k.he_always = ld32(him + kGifts) & kWinsAlways;
        // A player's presses come as he makes them. The computer decides at the beginning (XL 0x2DAE60: it waits 173 steps less 25 * skill * skill / 361, a little more or less by chance) and then
        // presses in every step that is left: 5 to 30 times, by its skill. So what it will have is known from the first step on, and is given out evenly here: who is ahead is ahead by the end too
        const std::uint32_t member = member_record(k.other);
        const float at = ldf(man + kTime), full = static_cast<float>(ld32(ld32(man + kData) + 4));
        if (state_of(member) == kAnswers) {
            const int waits = ld16(member + kWaits);
            k.ends = k.his + std::max(0, static_cast<int>(full - at) - waits - (waits ? 0 : 1));
        }
        const float his = std::max(static_cast<float>(k.his), static_cast<float>(k.ends) * std::min((at + 1) / full, 1.0f));
        // one press is one piece of the way, and so many more than the other fill the bar. With the item that wins every clash the other cannot get beyond the middle
        constexpr float kFull = 12;
        moves_to(std::clamp((static_cast<float>(k.mine) - his) / kFull, k.i_always ? 0.0f : -1.0f, k.he_always ? 0.0f : 1.0f));
        static const char *score = std::getenv("DW4_CLASH_SCORE");  // tests: <mine>:<the other's>, held in the last steps
        if (int a = 0, b = 0; score && at > full - 6 && std::sscanf(score, "%d:%d", &a, &b) == 2) st16(man + kPresses, static_cast<std::uint16_t>(a)), st16(him + kPresses, static_cast<std::uint16_t>(b));
        if (logs()) std::fprintf(stderr, "[clash] %llu: at %.2f (the other at %.2f of %u, pace %.2f and %.2f), presses %d to %d, who will have %d; the bar stands at %.2f\n", now(), at, ldf(him + kTime), ld32(ld32(him + kData) + 4), ldf(man + 0x4C), ldf(him + 0x4C), k.mine, k.his, k.ends, k.shown);
        return;
    }
    if (k.going) {  // it is over. Who was thrown out of it by something else has neither won nor lost
        const std::uint32_t his = ld16(character(k.other) + kMotion), my = ld16(man + kMotion);
        if (his == kLocked && !k.waited) return k.waited = true, k.seen = frame_count(), void();  // the other's comes a step later
        k.going = false;
        k.result = my == kWon ? 1 : my == kLost ? -1 : 0;
        const bool nobody = k.result < 0 && his == kLost;
        // when two players have clashed the first one does it for both
        const bool second = player == 1 && g_clash[0].seen + 8 >= frame_count() && g_clash[0].other == who;
        if (settings().clash_wave && k.result && !second) k.pushes = k.result > 0 ? 1 : nobody ? 3 : 2;
        std::fprintf(stderr, "[clash] frame %llu: player %u has %s, %d to %d presses (motions %X and %X)\n", now(), player + 1, k.result > 0 ? "won" : nobody ? "not won, nor has the other" : k.result ? "lost" : "been thrown out of it", k.mine, k.his, my, his);
        if (!k.result) return k = {}, void();
        if (nobody) k.shown = 0;
    }
    if (!k.result) return;
    k.seen = frame_count();
    if (k.shown != 0) moves_to(static_cast<float>(k.result));
    guests(c, man, k.after + 1);
    if (++k.after == kPushes && k.pushes) {
        if (k.pushes & 1) blast(c, k.who, k.other);
        if (k.pushes & 2) blast(c, k.other, k.who);
    }
    if (k.after > 60) k = {};
}

// ---- CLASH BAR
constexpr std::uint32_t kRoom = (own::kClash.end - own::kClash.at) / 2;  // for the bars of one picture
struct Piece {
    int u, v, w, h;
};
// How each game's own bar is made. A frame of an end, a side that is made as long as needed, and an end; in Empires with a piece in the middle. All of it half as large again as at the top right
struct Look {
    std::uint64_t frame, fill;     // pictures
    Piece left, side, right, middle, ink;
    int high, top, thick;          // of the frame; where the colour begins in it, and how high it is
};
constexpr Look kLookXl{0x8007E4C6294439C0, 0x8007E326294439C0, {64, 192, 16, 16}, {80, 192, 24, 16}, {104, 192, 16, 16}, {67, 192, 4, 16}, {248, 128, 8, 16}, 16, 5, 5};
constexpr Look kLookEmpires{0x8007E9E6294439C0, 0x8007E306294439C0, {48, 144, 4, 12}, {52, 144, 1, 12}, {68, 144, 4, 12}, {53, 144, 14, 12}, {124, 128, 4, 16}, 12, 4, 4};
// left: the player's colours from the end to where the two meet, and the other's from there to his end, as in the games
constexpr std::uint32_t kMine[2] = {0x402000, 0x533425}, kHis[2] = {0x331567, 0x200050};

void put(draw::Packet &p, std::uint32_t reg, std::uint64_t v) { p.two(v, reg); }
std::uint64_t corner(int x, int y) {  // in sixteenths of a dot, y in those of a line of the whole picture
    return std::uint64_t{kDepth} << 32 | static_cast<std::uint64_t>(static_cast<std::uint32_t>((y - 0xE00) / 2 + 0x8000) & 0xFFFF) << 16 | (static_cast<std::uint32_t>(x + 0x6C00) & 0xFFFF);
}
std::uint64_t dot(int u, int v) { return static_cast<std::uint64_t>(v * 16 + 8) << 16 | static_cast<std::uint64_t>(u * 16 + 8); }
std::uint64_t colour(std::uint32_t rgb, int alpha) { return 0x3F80000000000000ull | static_cast<std::uint64_t>(alpha) << 24 | rgb; }
std::uint64_t only(const Piece &o) {
    const auto at = [](int v, int bit) { return static_cast<std::uint64_t>(v) << bit; };
    return 0xAu | at(o.u, 4) | at(o.u + o.w - 1, 14) | at(o.v, 24) | at(o.v + o.h - 1, 34);
}

void bar(draw::Packet &p, const Look &l, const Clash &k, int middle, int line, int wide, int scale, int alpha) {  // scale: in eighths
    const int s = scale * 2, high = l.high * s, x0 = (middle - wide / 2) * 16, x1 = x0 + wide * 16, y0 = line * 16 - high / 2, in0 = x0 + l.left.w * s, in1 = x1 - l.right.w * s, half = l.middle.w * s / 2, mid = middle * 16;
    const bool split = running() == Game::Empires;  // the piece in the middle divides the colours
    const auto sprite = [&](const Piece &o, int a, int b) {
        put(p, 0x08, only(o)), put(p, 0x00, 0x156), put(p, 0x01, colour(0x808080, alpha));
        put(p, 0x03, dot(o.u, o.v)), put(p, 0x05, corner(a, y0)), put(p, 0x03, dot(o.u + o.w, o.v + o.h)), put(p, 0x05, corner(b, y0 + high));
    };
    const auto ink = [&](int a, int b, std::uint32_t from, std::uint32_t to) {
        if (b <= a) return;
        const int y = y0 + l.top * s, h = l.thick * s;
        put(p, 0x00, 0x15C);
        for (int i = 0; i < 4; ++i)
            put(p, 0x01, colour(i & 1 ? to : from, alpha)), put(p, 0x03, dot(l.ink.u + (i & 1 ? l.ink.w : 0), l.ink.v + (i & 2 ? l.ink.h : 0))), put(p, 0x05, corner(i & 1 ? b : a, y + (i & 2 ? h : 0)));
    };
    // where the two meet. In Empires what lies under the piece in the middle is left out of the way
    const int room = in1 - in0 - (split ? 2 * half : 0), way = static_cast<int>(std::lround((k.shown + 1) / 2 * static_cast<float>(room)));
    const int meet = in0 + way + (split && way > room / 2 ? 2 * half : 0), a = mid - (split ? half : 0), b = mid + (split ? half : 0);
    const auto frame = [&] {
        put(p, 0x14, 0x60), put(p, 0x06, l.frame);
        sprite(l.left, x0, in0), sprite(l.right, in1, x1);
        if (split) sprite(l.side, in0, a), sprite(l.side, b, in1);
        else sprite(l.side, in0, in1);
        sprite(l.middle, mid - half, mid + half);
    };
    put(p, 0x42, 0x8000000044ull), put(p, 0x47, 0x5000D);
    if (split) frame();  // that of Empires is dark inside, and the colours lie on it; that of Xtreme Legends lies on them
    put(p, 0x14, 0), put(p, 0x08, only(l.ink)), put(p, 0x06, l.fill);
    const auto mix = [](std::uint32_t from, std::uint32_t to, int n, int of) {
        std::uint32_t out = 0;
        for (int i = 0; i < 24; i += 8) out |= static_cast<std::uint32_t>(static_cast<int>(from >> i & 255) + (static_cast<int>(to >> i & 255) - static_cast<int>(from >> i & 255)) * n / std::max(of, 1)) << i;
        return out;
    };
    if (!split || meet <= a) {
        ink(in0, meet, kMine[0], kMine[1]);
        if (!split) ink(meet, in1, kHis[0], kHis[1]);
        else ink(meet, a, kHis[0], mix(kHis[0], kHis[1], a - meet, in1 - meet)), ink(b, in1, mix(kHis[0], kHis[1], b - meet, in1 - meet), kHis[1]);
    } else {
        ink(in0, a, kMine[0], mix(kMine[0], kMine[1], a - in0, meet - in0)), ink(b, meet, mix(kMine[0], kMine[1], b - in0, meet - in0), kMine[1]);
        ink(meet, in1, kHis[0], kHis[1]);
    }
    if (!split) frame();
}

void draw_bars() {
    if (!settings().clash_bar || ld32(of().step) & 0xB) return;  // the pause, or a scene of the story
    const std::uint32_t list = draw::draw_list();
    if (!ld32(list)) return;
    draw::Packet p(own::kClash.at + (ld32(draw::kBuffer) & 1) * kRoom);
    const std::uint32_t tag = p.at;
    for (int i = 0; i < 2; ++i) {
        const Clash &k = g_clash[i];
        if ((!k.going && !k.result) || k.seen + 8 < frame_count() || k.seen > frame_count()) continue;
        const int alpha = k.going ? std::min(k.steps * 12, 0x80) : std::clamp(0x80 - (k.after - 24) * 8, 0, 0x80);
        if (alpha <= 0) continue;
        if (p.at == tag) {
            if (static bool looked = false; !looked) {  // once: is it as empty as we think?
                looked = true;
                std::uint32_t used = 0;
                for (std::uint32_t a = own::kClash.at; a < own::kClash.end; a += 4) used += ld32(a) != 0;
                std::fprintf(stderr, used ? "[memory] the place of the clash bar was NOT empty: %u words\n" : "[clash] the bar's place in memory was empty\n", used);
            }
            p.two(0, 0xE);
        }
        // as in Dynasty Warriors 6: two fifths of the picture wide, its middle at 62 of 100 of the height
        const bool two = two_players();
        bar(p, running() == Game::Empires ? kLookEmpires : kLookXl, k, 320, two ? 139 + i * 224 : 278, 256, two ? 8 : 12, alpha);
    }
    if (p.at == tag) return;
    st64(tag, 0x1000000000008000ull | ((p.at - tag) / 16 - 1));
    const std::uint32_t quads = p.close();
    if (quads * 16 > kRoom) std::fprintf(stderr, "[clash] the bar needs %u bytes, there are %u\n", quads * 16, kRoom);
    // what is still open in the list is closed first, as the game's 0x102D10 does
    std::uint32_t to = ld32(list);
    for (; to & 12; to += 4) st32(to, 0);
    if (const std::uint32_t open = ld32(list + 8)) st32(open, ld32(open) + ((to - open) >> 4) - 1), st32(list + 8, 0);
    st32(to, 0x30000000u | quads), st32(to + 4, p.start), st32(to + 8, 0), st32(to + 12, 0), st32(list, to + 16);
    if (static bool told = false; !told) told = true, std::fprintf(stderr, "[clash] frame %llu: the bar is drawn, %u bytes\n", now(), quads * 16);
}
}  // namespace

std::uint32_t camera_moves(Cpu &c) {
    static bool inside = false;
    if (inside) return 0;
    const std::uint32_t record = c.r[4].w[0], who = ld8(record + kPlaying), view = ld8(record + kView), player = view == 2;
    if (who >= ld32(here().characters + 4) || view > 2) return 0;
    if (!player) forced(c);
    const Settings &s = settings();
    if (!s.clash_bar && !s.clash_camera && !s.clash_wave && !logs()) return 0;
    step(c, player, who);
    static std::uint64_t alone = std::getenv("DW4_CLASH_WAVE") ? std::strtoull(std::getenv("DW4_CLASH_WAVE"), nullptr, 10) : 0;  // tests: the blast alone at that frame, without a clash
    static int since = 0;
    if (alone && frame_count() >= alone && !player && since < 30) {
        if (++since == kPushes) blast(c, who, who);
        guests(c, character(who), since);
    }
    if (!camera::clash_before(view, s.clash_camera && g_clash[player].going)) return 0;
    // the game moves its own camera on, and what is shown is worked out from it and the circle
    inside = true;
    Guest g(c);
    g.arg(0, record), g.call(of().camera);
    inside = false;
    camera::clash_after(c, view, character(who), g_clash[player].going);
    return c.r[31].w[0] | kReturn;
}

bool flies_through(const Cpu &c) {
    const std::uint32_t who = c.r[4].w[0], whom = c.r[5].w[0], attack = c.r[6].w[0];
    const auto since = [](std::uint64_t then, std::uint64_t most) { return then && then <= frame_count() && frame_count() - then < most; };
    for (const Wave &w : g_waves)
        if (w.attack == attack && since(w.at, kGrows) && whom < g_thrown.size()) g_thrown[whom] = frame_count();
    return who < g_thrown.size() && since(g_thrown[who], kFlies) && ld32(attack + 4) == kBody;
}

std::uint32_t list_closes(Cpu &c) {
    draw_bars();
    return fps::drawn(c);
}

}  // namespace dw4ce::clash
