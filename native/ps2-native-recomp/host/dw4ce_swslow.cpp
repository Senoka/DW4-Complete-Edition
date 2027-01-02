// While one of the characters of Samurai Warriors uses his Musou, the others are slow, as in that game.
//
// There everybody but the officers is at a fifth of his speed from the moment a Musou begins until no one is in one any more (0x27A450, 0x27ACD0): soldiers, their captains, bodyguards and
// horses that carry no officer, friend and enemy. Every fifth picture their move goes on by one, and in between they are drawn as far as they would be (0x14DFB0, 0x23CAA0); how they walk, are
// pushed, turn and fall goes by a fifth of it in every picture (0x1EDAD0, 0x14EA20, 0x1EB710), and so does what they have thrown (0x200590). Their blows meet nobody (0x157CFC). Whom a blow of the Musou hits while he is slow
// staggers where he stands (0x15C668), in the air he hardly sinks (0x15C1D8), and when it is over all of them fall, one a few pictures after the other (0x27AD50).
//
// XL has the same routines for all of this but knows no slowness, so what stands in a fifth of the pictures there is made around them here. Nothing of it is kept in the game's memory: a saved
// state begins with everybody between two steps.
//
// Tests: DW4_SWSLOW=0 is without it, 2 always with it, whoever plays; DW4_SWSLOW_AIR=1 tells who is in the air and what flies (runs/aircheck.py).

#include "dw4ce_swslow.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_guest_where.hpp"
#include "dw4ce_swmoves.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace dw4ce::swslow {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u, kMost = 600, kPart = 5;  // a step in so many pictures
constexpr float kShare = 0.2f;
constexpr std::uint32_t kMove = 0x40, kNext = 0x42, kPicture = 0x44, kSpeed = 0x4C, kStands = 0x54, kRow = 0x5C, kPushed = 0x6C, kPush = 0x70, kFalls = 0x74, kTurns = 0x78, kAttack = 0x60, kWho = 0x19C, kIndex = 0x1AE, kCarries = 0x1AF,
                        kLife = 0x1DE, kRuns = 0x1EC, kWalks = 0x1F0;
constexpr std::uint32_t kNothingNext = 0x1FF, kFirstAttack = 150, kInTheAir = 0x20, kRiding = 0x8000000;
constexpr std::uint32_t kOfficers = 0x132, kHorsesEnd = 0x13D, kNobody = 0xFF;  // who: below the first the officers, then the horses, then everybody else, then the two players, then their bodyguards
constexpr std::uint32_t kThings = 64, kThing = 0xA0, kOfMusou = 12;

struct Slow {
    std::uint8_t part;      // pictures since his last step
    bool hit;               // by the Musou: he falls when it is over
    std::uint16_t move;
    std::uint32_t picture;
    float falls;            // how fast before the ground was asked for
};
std::array<Slow, kMost> g;
bool g_on = false;
thread_local bool t_inside = false;  // of each thread its own: how people stand is worked out on several at once (dw4ce_far.cpp)
std::uint32_t g_asked[4] = {};  // for the test: how often the steps and the ways were asked for in this picture, and how many of those slowly

float real(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void put(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }

// Also for 30 pictures of the last blow (0x27B4A0); asked once in every step
bool wanted() {
    static int left = 0;
    static const char test = [] { const char *v = std::getenv("DW4_SWSLOW"); return v ? *v : ' '; }();
    left = swmoves::anybody() ? 30 : std::max(left - 1, 0);
    return test != '0' && (left > 0 || test == '2');
}
std::uint32_t first_player() { return guests::at().first_player ? guests::at().first_player : ld32(0x36267C) - 4u; }
// Somebody the slowness is for
bool of_those(std::uint32_t man) {
    const std::uint32_t who = ld32(man + kWho);
    if (who < kOfficers || who - first_player() < 2) return false;
    if (who >= kHorsesEnd) return true;
    const std::uint32_t rider = ld8_wide(man + kCarries);
    return rider == kNobody || of_those(character(rider));
}
std::uint32_t everybody() { return std::min(ld32(here().characters + 4), kMost); }  // with the horses
bool there(std::uint32_t i) { return ld8_wide(character(i) + kIndex) == i; }
bool slow(std::uint32_t i) { return g_on && i < kMost && of_those(character(i)); }
std::uint32_t number_of(std::uint32_t man) { return (man - ld32(here().characters)) / here().character_size; }

// A routine of the game on the game's own registers, as if it were called here: most of these run little programs of the first vector unit, which has no others (a Guest would wait for ever)
// The time it takes counts as always when it is the routine the game itself asked for. The clock is that of the main processor; the others have none
std::uint32_t run(Cpu &c, std::uint32_t routine, bool counts = true) {
    constexpr std::int32_t kPlenty = 0x40000000;
    const auto back_to = c.r[31];
    const auto budget = c.budget;
    const bool main = &c == &g_cpu, was = std::exchange(t_inside, true), stood = main && std::exchange(g_clock_stands, true);
    c.budget = kPlenty;
    c.r[31].sd[0] = static_cast<std::int32_t>(Guest::kBack);
    c.pc = routine;
    while (c.pc != Guest::kBack && !(c.pc & kUnwind)) dispatch(c, 0, 0);
    if (main) g_clock_stands = stood;
    t_inside = was;
    c.budget = budget - (counts ? kPlenty - c.budget : 0), c.r[31] = back_to;
    return c.r[2].w[0];
}
// The one whose hook this is
void itself(Cpu &c, std::uint32_t routine) { run(c, routine); }
// Another one; afterwards everything is as before
std::uint32_t other(Cpu &c, std::uint32_t routine, std::uint32_t a0) {
    const Cpu all = c;
    c.r[29].sd[0] = static_cast<std::int32_t>((c.r[29].w[0] & ~15u) - 0x100), c.r[4].sd[0] = static_cast<std::int32_t>(a0);
    const std::uint32_t r = run(c, routine, false);
    c = all;
    return r;
}
// His picture is the same as before: what belongs to it has been done already. A move that has begun since his last step is at its first
bool again(std::uint32_t i) { return slow(i) && g[i].part && g[i].move == ld16(character(i) + kMove) && g[i].picture == ld32(character(i) + kPicture); }
std::uint32_t back(const Cpu &c) { return c.r[31].w[0] | kReturn; }

void all_fall(Cpu &c) {
    static constexpr std::uint32_t kFallings[] = {23, 25, 27, 29};  // to the front, to the back
    std::uint32_t how_many = 0;
    for (std::uint32_t i = 0; i < everybody(); ++i) {
        const std::uint32_t man = character(i);
        if (!g[i].hit || !there(i) || static_cast<std::int16_t>(ld16(man + kLife)) <= 0 || ld32(ld32(man + kRow)) & (kInTheAir | kRiding)) continue;
        Guest g2(c);
        g2.argf(0, 0), g2.arg(0, kFallings[static_cast<std::uint32_t>(std::rand()) % std::size(kFallings)]), g2.arg(1, i), g2.call(here().motion_begins);
        put(man + kStands, static_cast<float>(std::rand() % 5)), ++how_many;
    }
    if (std::getenv("DW4_DW5_LOG")) std::fprintf(stderr, "[swslow] frame %llu: over, %u fall\n", static_cast<unsigned long long>(frame_count()), how_many);
}

}  // namespace

// 0x12CBA0, 0x12D1F0: a step of the battle begins
std::uint32_t begins(Cpu &c) {
    const bool on = wanted();
    if (on == g_on) return 0;
    if (!on) all_fall(c);
    g = {}, g_on = on;
    if (on && std::getenv("DW4_DW5_LOG")) {
        std::uint32_t slowed = 0, all = 0;
        for (std::uint32_t i = 0; i < everybody(); ++i) all += there(i), slowed += there(i) && slow(i);
        std::fprintf(stderr, "[swslow] frame %llu: begins, %u of %u are slow (players from %X)\n", static_cast<unsigned long long>(frame_count()), slowed, all, first_player());
        for (std::uint32_t i = 0; i < everybody() && i < 24; ++i)
            if (there(i)) std::fprintf(stderr, "[swslow] %u is %X, slow %d, carries %u\n", i, ld32(character(i) + kWho), slow(i), ld8_wide(character(i) + kCarries));
    }
    return 0;
}

// 0x1C0190: the move of somebody (a0 his number) goes on by a picture
std::uint32_t goes_on(Cpu &c) {
    const std::uint32_t i = c.r[4].w[0];
    ++g_asked[0];
    if (t_inside || !slow(i)) return 0;
    ++g_asked[1];
    const std::uint32_t man = character(i);
    Slow &s = g[i];
    if (!again(i)) s.part = 0;
    const auto turn = [&] {
        if (!real(man + kTurns)) return;
        const float speed = real(man + kSpeed);
        put(man + kSpeed, speed * kShare);
        other(c, guests::at().turns, man);
        put(man + kSpeed, speed);
    };
    if (++s.part < kPart) {
        turn();
    } else {
        s.part = 0;
        const float turns = real(man + kTurns);
        const std::uint32_t move = ld16(man + kMove);
        put(man + kTurns, 0), itself(c, guests::at().goes_on);
        if (ld16(man + kMove) == move && real(man + kTurns) == 0) put(man + kTurns, turns), turn();
    }
    s.move = ld16(man + kMove), s.picture = ld32(man + kPicture);
    return back(c);
}

// 0x1C54B0 (a0 his number): the sounds of this picture; 0x1DCE60, 0x1DBEF0 (a0 his record of what is drawn): dust, steps. Once for each picture of the move
std::uint32_t sounds(Cpu &c) { return again(c.r[4].w[0]) ? back(c) : 0; }
std::uint32_t steps(Cpu &c) {
    const std::uint32_t i = ld32(c.r[4].w[0] + 0x28);
    return i != kNobody && again(i) ? back(c) : 0;
}

// 0x1D8AA0, for horses 0x1D90D0 (a0 who): where he is in this picture
std::uint32_t walks_by(Cpu &c, std::uint32_t routine) {
    const std::uint32_t man = c.r[4].w[0], i = number_of(man);
    ++g_asked[2];
    if (t_inside || !slow(i)) return 0;
    ++g_asked[3];
    std::array<float, 4> was;
    constexpr std::array<std::uint32_t, 4> kAll = {kPush, kFalls, kRuns, kWalks};
    for (std::size_t k = 0; k < was.size(); ++k) was[k] = real(man + kAll[k]), put(man + kAll[k], was[k] * kShare);
    itself(c, routine);
    for (std::size_t k = 0; k < was.size(); ++k) put(man + kAll[k], k == 0 && !g[i].part ? was[k] * 0.5f : was[k]);  // (a push is half as strong after every step)
    return back(c);
}
std::uint32_t walks(Cpu &c) { return walks_by(c, guests::at().walks); }
std::uint32_t rides(Cpu &c) { return walks_by(c, guests::at().rides); }

namespace {
// DW4_SWSLOW_AIR=1: everybody who is in the air and everything that flies, in every picture
void tell_air() {
    static const bool on = std::getenv("DW4_SWSLOW_AIR") != nullptr;
    if (!on || !ld32(here().characters)) return;
    const auto now = static_cast<unsigned long long>(frame_count());
    std::uint32_t lives = 0;
    for (std::uint32_t i = 0; i < everybody(); ++i) lives += there(i) ? static_cast<std::uint32_t>(std::max<int>(0, static_cast<std::int16_t>(ld16(character(i) + kLife)))) : 0;
    std::fprintf(stderr, "[asked] %llu steps %u slow %u ways %u slow %u life %u of all %u\n", now, g_asked[0], g_asked[1], g_asked[2], g_asked[3], ld16(character(0) + kLife), lives);
    std::fill(std::begin(g_asked), std::end(g_asked), 0);
    for (std::uint32_t i = 0; i < everybody(); ++i)
        if (const std::uint32_t man = character(i); there(i) && ld32(ld32(man + kRow)) & kInTheAir) std::fprintf(stderr, "[air] %llu %u %u %.2f %.1f %.2f who %X slow %d part %d was %.2f carries %u back %X row %X\n", now, i, ld16(man + kMove), static_cast<double>(real(man + kPicture)), static_cast<double>(real(man + 0x94)), static_cast<double>(real(man + kFalls)), ld32(man + kWho), slow(i), g[i].part, static_cast<double>(g[i].falls), ld8_wide(man + kCarries), ld32(man + 0x1A0), ld32(ld32(man + kRow)));
    if (const std::uint32_t all = ld32(guests::at().things))
        for (std::uint32_t i = 0; i < kThings; ++i)
            if (const std::uint32_t it = all + i * kThing; ld8(it + 0x56)) std::fprintf(stderr, "[fly] %llu %u %u %X %d %.1f %.1f %.1f\n", now, i, ld32(it + 0x4C), ld8(it + 0x5A), ld16(it + 0x50), static_cast<double>(real(it + 0x20)), static_cast<double>(real(it + 0x24)), static_cast<double>(real(it + 0x28)));
}
}  // namespace

// 0x1D7E90: the ground under everybody; who is in the air falls faster. 0x1D73E0 comes right after it
std::uint32_t before_ground(Cpu &) {
    if (g_on)
        for (std::uint32_t i = 0; i < everybody(); ++i) g[i].falls = real(character(i) + kFalls);
    return 0;
}
std::uint32_t after_ground(Cpu &) {
    tell_air();
    if (!g_on) return 0;
    for (std::uint32_t i = 0; i < everybody(); ++i) {
        const std::uint32_t man = character(i);
        const float more = g[i].falls - real(man + kFalls);
        if (more > 0.4f && more < 13.5f && there(i) && slow(i) && ld32(ld32(man + kRow)) & kInTheAir && ld16(man + kNext) == kNothingNext) put(man + kFalls, g[i].falls - more * kShare);
    }
    return 0;
}

// 0x1D7650 (a0 the number of his record): how he stands in this picture
std::uint32_t stands(Cpu &c) {
    if (t_inside || !g_on) return 0;
    const std::uint32_t all = drawing_records(), i = ld32(all + c.r[4].w[0] * 0x40 + 0x28);
    if (i == kNobody || !again(i) || real(character(i) + kStands) > 0) return 0;
    const std::uint32_t at = character(i) + kPicture, was = ld32(at);
    put(at, real(at) + real(character(i) + kSpeed) * kShare * static_cast<float>(g[i].part));
    itself(c, guests::at().stands);
    st32(at, was);
    return back(c);
}

// 0x1E2D20: what flies
std::uint32_t flies(Cpu &c) {
    const std::uint32_t all = ld32(guests::at().things);
    if (t_inside || !g_on || !all) return 0;
    static std::uint32_t pictures = 0;
    const bool step = ++pictures % kPart == 0;
    std::array<std::array<std::uint32_t, 0x54 / 4>, kThings> was;
    std::array<bool, kThings> of{};
    for (std::uint32_t i = 0; i < kThings; ++i) {
        const std::uint32_t it = all + i * kThing, who = ld32(it + 0x4C);
        of[i] = ld8(it + 0x56) && who < kMost && who != kNobody && slow(who);
        if (of[i]) std::memcpy(was[i].data(), g_ram + it, sizeof was[i]);
    }
    itself(c, guests::at().flies);
    for (std::uint32_t i = 0; i < kThings; ++i) {
        const std::uint32_t it = all + i * kThing;
        if (!of[i] || !ld8(it + 0x56) || ld32(it + 0x4C) != was[i][0x4C / 4]) continue;
        for (std::uint32_t k = 0x20; k < 0x2C; k += 4) {
            const float from = std::bit_cast<float>(was[i][k / 4]);
            put(it + k, from + (real(it + k) - from) * kShare);
        }
        if (step) continue;
        std::memcpy(g_ram + it, was[i].data(), 0x20), st32(it + 0x44, was[i][0x44 / 4]), st32(it + 0x50, was[i][0x50 / 4]);
    }
    return back(c);
}

// 0x1BA770 (a0 his number): he is in the pictures of his attack in which it throws something; 0x1C39E0 (a0 who): an archer shoots. Once for each picture of the move (0x151DD0). 0x1BAF70 (a0 whose blow, a1 whom it may meet): the blows of
// those who are slow meet nobody (0x157CFC)
std::uint32_t throws(Cpu &c) {
    if (!again(c.r[4].w[0])) return 0;
    c.r[2].sd[0] = 0;
    return back(c);
}
std::uint32_t shoots(Cpu &c) { return again(number_of(c.r[4].w[0])) ? back(c) : 0; }
std::uint32_t meets(Cpu &c) {
    if (!slow(c.r[4].w[0])) return 0;
    c.r[2].sd[0] = 0;
    return back(c);
}

// 0x1BC990: what a blow does to somebody (a0 the blow, a1 whose, 255 nobody's, a2 to whom; t2, t3 special cases; f12 from where); v0 the move, -1 none
std::uint32_t struck(Cpu &c) {
    const std::uint32_t from = c.r[5].w[0], man = c.r[6].w[0];
    if (t_inside || !g_on || c.r[10].w[0] || c.r[11].w[0]) return 0;
    const std::uint32_t p = from == kNobody || from >= everybody() ? dw5::kSlots : dw5::slot_of(character(from)), i = number_of(man);
    if (!slow(i) || !(g[i].hit || (p < dw5::kSlots && swmoves::lasts(p))) || ld32(ld32(man + kRow)) & kRiding) return 0;  // (who staggers goes on with that, whoever hits him: 0x15C150)
    std::uint32_t move = run(c, guests::at().struck);
    if (move != ~0u) {
        if (ld32(ld32(man + kRow)) & kInTheAir) {
            move = 25, put(man + kFalls, -0.2f);
        } else {
            static constexpr std::uint32_t kStaggers[] = {17, 18, 21, 22};
            std::uint32_t k = static_cast<std::uint32_t>(std::rand()) % 4;
            if (kStaggers[k] == ld16(man + kMove)) k = (k + 1) % 4;
            move = kStaggers[k], g[i].hit = true, put(man + kFalls, 0);
            if (std::getenv("DW4_DW5_LOG")) std::fprintf(stderr, "[swslow] %llu: %u staggers, %u, life %u\n", static_cast<unsigned long long>(frame_count()), i, move, ld16(man + kLife));
        }
    }
    c.r[2].sd[0] = static_cast<std::int32_t>(move);
    return back(c);
}

}  // namespace dw4ce::swslow
