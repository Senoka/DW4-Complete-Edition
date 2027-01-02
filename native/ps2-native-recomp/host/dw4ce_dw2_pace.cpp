// DW2 Mode: how its armies march. Xtreme Legends moves squads over the map much as Dynasty Warriors 2 does (the same makers, the same steps), with four differences that matter in these stages:
// - How many are let into a piece of land of 5,000. Both games stop at 28 people of a side and 37 of both (here 0x15FB90, there 0x21AAF8), and that is what paces a battle of Dynasty Warriors 2: armies
//   come one after another, the rest waits behind them. Here SQUAD SIZE and MASS BATTLES take those limits away. In a battle of this game that is what the options are for; the stages of Dynasty Warriors 2
//   have up to 360 squads, and whole armies went off in one heap, 809 people of a side on one piece of land. Now both numbers grow with the size of the squads instead, so as many SQUADS as in the original
//   are on the way and in a fight at once, and MASS BATTLES lets half as many again in.
// - A squad that has been let in takes its post at once, not when it has arrived.
// - How far a squad sees: 8,000 there, to the next piece of land (0x21BAA0), 4,000 here. So the garrisons answer whoever comes up to them, and a battle finds the player as soon as there.
// - Who may not go on stands at his post until there is room. Here he looked for another post every time, so whole armies ran to and fro before the gates.
// And two things about its gates: a list of the game is too short for a stage of ours (ways_in), and who is asked which gates are open (gates_are, below).
// DW4_DW2_PACE=game leaves all of it to the game, to compare; DW4_DW2_PACE=gates all but the gates.

#include "dw4ce_dw2.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_guest.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::dw2 {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kSquads = 0x490CF0, kSquadBytes = 0x68, kSquadsInAll = 510, kLand = 0x49DCA0;  // a word for each piece of land, 32 x 32: its record
// of a squad: its place, where it walks to, the piece of land it is in, the one it goes to next, the one it wants to, its people, side, class, marks, what it does
constexpr std::uint32_t kPlace = 0x10, kWalksTo = 0x20, kIn = 0x42, kNext = 0x44, kGoal = 0x46, kSide = 0x4E, kPeople = 0x50, kClass = 0x54, kMarks = 0x5C, kDoes = 0x64, kGoesFor = 0x34;
constexpr std::uint32_t kLetIn = 0x400, kCalledBack = 0x40;  // of the marks: it has been let into the next piece of land and goes there; it does not fight
constexpr std::uint32_t kShutNow = 0x23, kPosts = 0x25;      // of a piece of land: which of the eight ways out are shut with the gates as they are; how many posts it has
constexpr int kOfOneSide = 28, kOfBoth = 37, kSquad = 5;     // 0x21AC20 and 0x21AD3C in Dynasty Warriors 2, 0x15FC74 and 0x15FCA4 here; the people of an ordinary squad in both

const char *asked_for() {
    static const char *v = std::getenv("DW4_DW2_PACE");
    return v ? v : "";
}
bool as_the_game() {
    static const bool off = !std::strcmp(asked_for(), "game") || !std::strcmp(asked_for(), "gates");
    return off || stage() < 0;
}

std::uint32_t land(std::uint32_t block) {  // block: the address of two bytes, x and z
    const std::uint32_t x = ld8(block), z = ld8(block + 1);
    return x < 32 && z < 32 ? ld32(kLand + x * 0x80 + z * 4) : 0;
}

// Is the way from one piece of land to the one beside it shut: a wall, or a gate whose captain still stands
bool shut(std::uint32_t from, int dx, int dz) {
    static constexpr std::int8_t kWays[3][3] = {{7, 6, 5}, {0, -1, 4}, {1, 2, 3}};  // by x and z: one less, the same, one more
    if (dx < -1 || dx > 1 || dz < -1 || dz > 1 || (!dx && !dz)) return false;
    const std::uint32_t at = land(from);
    return at && ld8(at + kShutNow) >> kWays[dx + 1][dz + 1] & 1;
}
bool shut(std::uint32_t from, std::uint32_t to) { return shut(from, static_cast<int>(ld8(to)) - static_cast<int>(ld8(from)), static_cast<int>(ld8(to + 1)) - static_cast<int>(ld8(from + 1))); }

// Does this squad go where it likes: the players, and who follows them. They do not count either, or they would keep everybody else out
bool free_to_go(std::uint32_t squad) {
    const std::uint32_t of = ld8(squad + kClass);
    return of == 0 || of == 5 || force::one_of(squad);
}

// Who is on a piece of land, as Dynasty Warriors 2 counts it (0x218E58): the people of each side where they stand, the squads where they have been let in. Counted once a picture, and a squad that is let in
// is added at once
struct Crowd {
    std::uint16_t people[2];
    std::uint16_t squads;
};
std::array<std::array<Crowd, 32>, 32> g_crowd;
std::uint64_t g_counted = 0;

void count() {
    if (g_counted == frame_count()) return;
    g_counted = frame_count(), g_crowd = {};
    for (std::uint32_t i = 0; i < kSquadsInAll; ++i) {
        const std::uint32_t s = kSquads + i * kSquadBytes, n = ld8(s + kPeople);
        if (!n || free_to_go(s)) continue;
        const std::uint32_t side = ld8(s + kSide) & 1, in_x = ld8(s + kIn), in_z = ld8(s + kIn + 1);
        std::uint32_t x = in_x, z = in_z;
        if (ld32(s + kMarks) & kLetIn) {
            const float to_x = std::bit_cast<float>(ld32(s + kWalksTo)), to_z = std::bit_cast<float>(ld32(s + kWalksTo + 4));
            if (to_x >= 0 && to_x < 160000 && to_z >= 0 && to_z < 160000) x = static_cast<std::uint32_t>(to_x / 5000), z = static_cast<std::uint32_t>(to_z / 5000);
        }
        if (in_x < 32 && in_z < 32) g_crowd[in_x][in_z].people[side] = static_cast<std::uint16_t>(g_crowd[in_x][in_z].people[side] + n);
        if (x < 32 && z < 32) ++g_crowd[x][z].squads;
    }
}

// Would n more people of a side be too many there?
bool too_many(const Crowd &q, std::uint32_t side, int n) {
    const int size = settings().squad > kSquad ? settings().squad : kSquad, more = settings().crowded ? 3 : 2;  // halves
    return (q.people[side] + n) * 2 * kSquad > (kOfOneSide - 1) * size * more || (q.people[0] + q.people[1] + n) * 2 * kSquad > (kOfBoth - 1) * size * more;
}

// Is there room for n more people of a side there? goes: they go there now
bool room_for(std::uint32_t block, int side, int n, bool goes) {
    const std::uint32_t at = land(block);
    if (!at) return false;
    count();
    Crowd &q = g_crowd[ld8(block)][ld8(block + 1)];
    if (too_many(q, static_cast<std::uint32_t>(side), n) || q.squads >= ld8(at + kPosts)) return false;
    if (goes) ++q.squads;
    return true;
}
// For the squad on the piece of land it goes to next
bool room(std::uint32_t squad, bool goes) {
    return !shut(squad + kIn, squad + kNext) && room_for(squad + kNext, ld8(squad + kSide) & 1, static_cast<int>(ld8(squad + kPeople)), goes);
}

}  // namespace

// 0x1671C0, when a battle is loaded: the list of the places where people come in from outside (mark 2 of a piece of land), at 0x49DC80. It has room for 16, and none of the game's own 88 maps has more; the
// Yellow Turban Rebellion has 20. The game counts to 16 but writes the next one all the same, and right behind the list lies the table of the land: its first entry was no longer empty. Whatever is dealt out
// to all pieces of land in turn was off by one from then on, above all which ways are shut (0x165290), each time a gate opened: the gate itself stayed shut for the armies, others opened or closed
std::uint32_t ways_in(Cpu &c) {
    if (stage() < 0 || !std::strcmp(asked_for(), "game")) return 0;
    constexpr std::uint32_t kList = 0x49DC80, kRoom = 16, kPieceMarks = 0x22, kFromOutside = 2;
    std::uint32_t n = 0;
    for (std::uint32_t i = 0; i < 1024 && n < kRoom; ++i)
        if (const std::uint32_t at = ld32(kLand + i * 4); at && ld8(at + kPieceMarks) & kFromOutside) st8(kList + n * 2, static_cast<std::uint8_t>(i / 32)), st8(kList + n * 2 + 1, static_cast<std::uint8_t>(i % 32)), ++n;
    st8(c.r[28].w[0] - 0x7AD0, static_cast<std::uint8_t>(n));
    return c.r[31].w[0] | kReturn;
}

// 0x165550, a0 which gates are open (a bit for each): noted before the map is loaded. A battle of this game begins with 0xFF, all open, and its script shuts them; ours have no such lines, a gate is shut until its
// captain falls. And the game keeps of it what the stage it believes to be in can have, our number of gates is not known yet then: so in two stages all gates were open for the armies from the beginning
// (Guan Du and He Fei), and in the others a gate that had opened was shut again after CONTINUE (0x168020)
// What is saved has room for five; the sixth of Hu Lao Gate goes into a bit nobody uses
constexpr std::uint32_t kGates = 0x7AE4, kSavedGates = 0x30A0, kSixth = 0x20;  // below gp; of what is saved
bool g_sixth = false;
std::uint32_t gates_are(Cpu &c) {
    if (stage() < 0 || !std::strcmp(asked_for(), "game")) return 0;
    constexpr std::uint32_t kAllOpen = 0xFF;
    const std::uint32_t open = c.r[4].w[0];
    const bool saved = c.r[31].w[0] >= 0x168020 && c.r[31].w[0] < 0x1680D0;
    st32(c.r[28].w[0] - kGates, open == kAllOpen ? 0 : open | (saved && g_sixth ? kSixth : 0));
    return c.r[31].w[0] | kReturn;
}
std::uint32_t gates_loaded(Cpu &c) { return g_sixth = stage() >= 0 && ld32(c.r[4].w[0] + kSavedGates) >> 31, 0; }  // 0x168020, a0 what was saved
std::uint32_t gates_saved(Cpu &c) {                                                                               // 0x1680D0, a0 where it is saved
    if (stage() >= 0 && ld32(c.r[28].w[0] - kGates) & kSixth) st32(c.r[4].w[0] + kSavedGates, ld32(c.r[4].w[0] + kSavedGates) | 0x80000000);
    return 0;
}

struct Asked { std::uint64_t when = 0; std::uint16_t to = 0; char how = '-'; };  // for DW4_OVER
std::array<Asked, 510> g_asked;

// 0x15FB90, a0 a squad: may it enter the next piece of land?
std::uint32_t may_enter(Cpu &c) {
    if (as_the_game()) return 0;
    const std::uint32_t squad = c.r[4].w[0], does = ld8(squad + kDoes);
    // Nobody but the player goes through a gate that is shut. As in the game the player, those who follow him, who is called back and who retreats (8 to 11) need no room
    const bool may = ld8(squad + kClass) == 0 || (!shut(squad + kIn, squad + kNext) && (free_to_go(squad) || ld32(squad + kMarks) & kCalledBack || (does >= 8 && does <= 11) || room(squad, true)));
    c.r[2].sd[0] = may;
    if (may && is_squad(squad)) g_asked[(squad - kSquads) / kSquadBytes] = {frame_count(), static_cast<std::uint16_t>(ld16(squad + kNext)), free_to_go(squad) ? 'f' : ld32(squad + kMarks) & kCalledBack ? 'c' : does >= 8 && does <= 11 ? 'r' : 'y'};
    return c.r[31].w[0] | kReturn;
}

// 0x162100, a0 a squad, a1 a place: it is to walk there. Asked by 0x15FD30, which has just chosen a post in the next piece of land on its way. Who cannot go on, for want of room, before a gate that is
// shut or because no way leads there, stays at the post where he is
std::uint32_t walks_to(Cpu &c) {
    if (as_the_game() || c.r[31].w[0] < 0x15FD30 || c.r[31].w[0] >= 0x15FF70) return 0;
    const std::uint32_t squad = c.r[4].w[0], does = ld8(squad + kDoes);
    if (ld8(squad + kClass) == 0) return 0;
    if (!shut(squad + kIn, squad + kNext) && (free_to_go(squad) || ld32(squad + kMarks) & kCalledBack || (does >= 8 && does <= 11))) return 0;
    const bool there = ld16(squad + kIn) == ld16(squad + kNext);
    if (there ? ld16(squad + kIn) == ld16(squad + kGoal) : room(squad, false)) return 0;
    c.r[5].sd[0] = static_cast<std::int32_t>(squad + kPlace);
    return 0;
}

// A battle that was interrupted in 1.29.1 or before goes on with events that are numbered otherwise now, and what is saved only says which NUMBERS have happened. So that it can be won and lost in any case,
// its two ends (kinds 7 and 8) count as not having happened yet
void an_old_battle() {
    if (!old_battle()) return;
    const std::uint32_t script = ld32(0x3628B4), n = script ? ld32(script) : 0;
    for (std::uint32_t i = 0; i < n && n < 256; ++i)
        if (const std::uint32_t e = ld32(script + 4 + 4 * i); e && (ld8(e + 1) == 7 || ld8(e + 1) == 8)) {
            std::fprintf(stderr, "[dw2] an older battle: event %u of kind %u had the mark %u\n", i, ld8(e + 1), ld8(e));
            st8(e, 0);
        }
}

// Once a picture (0x160938): who has been let in, but the piece of land has filled up while he was on his way, stops where he is and thinks again. So it is in Dynasty Warriors 2, where a squad is asked again and
// again (0x21AAF8); here it is asked once, and all that had asked at the same time went on, 59 of a side on one piece. He gives back his new post as he does for any other way (0x162100)
void think_again(const Cpu &c) {
    an_old_battle();
    if (as_the_game()) return;
    count();
    for (std::uint32_t i = 0; i < kSquadsInAll; ++i) {
        const std::uint32_t s = kSquads + i * kSquadBytes, n = ld8(s + kPeople), marks = ld32(s + kMarks), does = ld8(s + kDoes);
        if (!n || !(marks & kLetIn) || marks & kCalledBack || (does != 1 && does != 2 && does != 3 && does != 14) || free_to_go(s)) continue;  // who marches, or goes for somebody
        const float to_x = std::bit_cast<float>(ld32(s + kWalksTo)), to_z = std::bit_cast<float>(ld32(s + kWalksTo + 4));
        if (to_x < 0 || to_x >= 160000 || to_z < 0 || to_z >= 160000) continue;
        const auto x = static_cast<std::uint32_t>(to_x / 5000), z = static_cast<std::uint32_t>(to_z / 5000);
        if ((x == ld8(s + kIn) && z == ld8(s + kIn + 1)) || !too_many(g_crowd[x][z], ld8(s + kSide) & 1, static_cast<int>(n))) continue;
        Guest g(c);
        g.arg(0, s), g.arg(1, s + kPlace), g.call(0x162100);
        st16(s + kGoesFor, 0), st8(s + kDoes, 0);
    }
}

// 0x1609F0, a0 a beaten squad: may it come back where its captain stands? Only when there is room (0x21B368 in Dynasty Warriors 2); with MASS BATTLES the game no longer asked
std::uint32_t comes_back(Cpu &c) {
    const std::uint32_t squad = c.r[4].w[0];
    if (as_the_game() || free_to_go(squad) || ld32(squad + kMarks) & 1) return 0;
    const std::uint32_t side = ld8(squad + kSide) & 1, row = ld32(0x3626B0 + side * 4) + ld8(squad + 0x4F) * 16;
    if (room_for(row + 8, static_cast<int>(side), settings().squad > kSquad ? settings().squad : kSquad, false)) return 0;
    c.r[2].sd[0] = 0;
    return c.r[31].w[0] | kReturn;
}

// Whom a squad goes for. The game looks 4 squares of 1,000 far from its post (3 and 2 for guards, which stays), in three places; here those ask for 8
bool looks_far(std::uint32_t squad) {
    const std::uint32_t of = ld8(squad + kClass);
    return !as_the_game() && !free_to_go(squad) && of != 1 && of != 2;  // the commanders in chief look 3,000 far in both
}
std::uint32_t g_asks = 0;                          // the squad of the last question below
std::uint32_t chooses_from(Cpu &c) {               // 0x246A58, s5 the squad, v0 how far off somebody may be, before it is asked for more
    if (looks_far(c.r[21].w[0])) c.r[2].sd[0] = 0x45FA0000;  // 8,000
    return 0;
}
std::uint32_t chosen_within(Cpu &c) { return looks_far(c.r[21].w[0]) ? c.r[17].sd[0] = 8, 0 : 0; }   // 0x246C4C
std::uint32_t player_within(Cpu &c) { return looks_far(c.r[19].w[0]) ? c.r[17].sd[0] = 8, 0 : 0; }   // 0x246E84, officers and archers ask for the player first
std::uint32_t second_within(Cpu &c) { return looks_far(c.r[19].w[0]) ? c.r[20].sd[0] = 8, 0 : 0; }   // 0x246FC4
std::uint32_t goes_within(Cpu &c) { return g_asks && looks_far(g_asks) ? c.r[18].sd[0] = 8, 0 : 0; }  // 0x2471DC, behind the question below

// 0x247230, a0 a squad, a1 one of the enemy: can it be a target? Farther off than the game looks only what Dynasty Warriors 2 takes: the player, or who stands on the next piece of land, when there is room
// for one squad more and no wall between
std::uint32_t may_be_target(Cpu &c) {
    const std::uint32_t squad = c.r[4].w[0], whom = c.r[5].w[0];
    g_asks = is_squad(squad) ? squad : 0;
    if (!is_squad(squad) || !is_squad(whom) || !looks_far(squad)) return 0;
    constexpr std::uint32_t kSquare = 0x4A;        // the square of 1,000 it is in
    const auto apart = [&](std::uint32_t field) { return std::array{static_cast<int>(ld8(whom + field)) - static_cast<int>(ld8(squad + field)), static_cast<int>(ld8(whom + field + 1)) - static_cast<int>(ld8(squad + field + 1))}; };
    const auto squares = apart(kSquare), pieces = apart(kIn);
    if (std::abs(squares[0]) <= 4 && std::abs(squares[1]) <= 4) return 0;
    const auto at = [](std::uint32_t where) { return std::bit_cast<float>(ld32(where)); };
    bool can = std::hypot(at(whom + kPlace) - at(squad + kPlace), at(whom + kPlace + 4) - at(squad + kPlace + 4)) < 8000;
    if (can && (pieces[0] || pieces[1])) {
        const auto one = [](int v) { return v < 0 ? -1 : v > 0 ? 1 : 0; };
        can = !shut(squad + kIn, one(pieces[0]), one(pieces[1])) &&
              (ld8(whom + kClass) == 0 || (std::abs(pieces[0]) < 2 && std::abs(pieces[1]) < 2 && room_for(whom + kIn, ld8(squad + kSide) & 1, static_cast<int>(ld8(squad + kPeople)), false)));
    }
    if (can) return 0;
    c.r[2].sd[0] = 0;
    return c.r[31].w[0] | kReturn;
}

// For tests: what is to happen so many pictures after the battle began. DW4_FELL=<pictures>:<squad>+...: the squad falls, 0 to 254 of the player's side, from 255 on the other's.
// DW4_PUT=<pictures>:<x>:<z>: the player is put there, on the ground
std::uint64_t g_began = 0;
void fell(const Cpu &c) {
    static const char *spec = std::getenv("DW4_FELL"), *there = std::getenv("DW4_PUT");
    if (!g_began) return;
    const std::uint64_t now = frame_count() - g_began;
    unsigned long long at = 0;
    unsigned squad = 0;
    while (spec && std::sscanf(spec, "%llu:%u", &at, &squad) == 2 && now >= at) {
        spec = std::strchr(spec, '+') ? std::strchr(spec, '+') + 1 : nullptr;
        Guest g(c);
        g.arg(0, kSquads + squad * kSquadBytes), g.call(0x161E00);
        std::fprintf(stderr, "[falls] squad %u in frame %llu\n", squad, static_cast<unsigned long long>(frame_count()));
    }
    // DW4_WHY=<squad>: every five seconds why that one does not go on, and which gates are open
    static const char *why = std::getenv("DW4_WHY");
    if (static std::uint64_t told = 0; why && stage() >= 0 && now >= told + 300) {
        told = now;
        const std::uint32_t s = kSquads + static_cast<std::uint32_t>(std::atoi(why)) * kSquadBytes, at = land(s + kNext), from = land(s + kIn);
        count();
        const Crowd &q = g_crowd[ld8(s + kNext) & 31][ld8(s + kNext + 1) & 31];
        std::string pieces;
        for (std::uint32_t k = 0; k < 1024; ++k) if (ld32(kLand + k * 4)) pieces += (k % 32 || pieces.empty() ? " " : " ") + std::to_string(k / 32) + "," + std::to_string(k % 32);
        std::fprintf(stderr, "[land] %llu:%s\n", static_cast<unsigned long long>(now), pieces.c_str());
        std::fprintf(stderr, "[why] %llu: gates %X, flags %X; in %u %u next %u %u goal %u %u, does %u, marks %X; shut now %02X, walled %02X, %s; there %u and %u people, %u squads of %u posts\n", static_cast<unsigned long long>(now), ld32(c.r[28].w[0] - kGates), ld32(0x3626F0),
                     ld8(s + kIn), ld8(s + kIn + 1), ld8(s + kNext), ld8(s + kNext + 1), ld8(s + kGoal), ld8(s + kGoal + 1), ld8(s + kDoes), ld32(s + kMarks), from ? ld8(from + kShutNow) : 0, from ? ld8(from + 0x24) : 0,
                     shut(s + kIn, s + kNext) ? "shut" : "open", q.people[0], q.people[1], q.squads, at ? ld8(at + kPosts) : 0);
    }
    // DW4_OVER=1: whoever comes onto a piece of land where there are too many of his side then, and when he was let in there (y: for room, f: goes where he likes, c: called back, r: retreats)
    if (static const bool over = std::getenv("DW4_OVER") != nullptr; over && !as_the_game()) {
        static std::array<std::uint16_t, 510> was{};
        count();
        for (std::uint32_t i = 0; i < kSquadsInAll; ++i) {
            const std::uint32_t s = kSquads + i * kSquadBytes, in = ld16(s + kIn), side = ld8(s + kSide) & 1;
            if (!ld8(s + kPeople) || was[i] == in) { was[i] = static_cast<std::uint16_t>(in); continue; }
            int people = 0;
            for (std::uint32_t k = 0; k < kSquadsInAll; ++k) if (const std::uint32_t q = kSquads + k * kSquadBytes; ld16(q + kIn) == in && (ld8(q + kSide) & 1) == side && !free_to_go(q)) people += ld8(q + kPeople);
            if (was[i] && people >= kOfOneSide) std::fprintf(stderr, "[over] %llu: squad %u (order %u, does %u, marks %X) from %u %u into %u %u, %d people; counted %u; let in '%c' %lld ago to %u %u\n", static_cast<unsigned long long>(now), i, ld8(s + 0x53), ld8(s + kDoes), ld32(s + kMarks),
                                                         was[i] & 255, was[i] >> 8, in & 255, in >> 8, people, g_crowd[in & 31][in >> 8 & 31].people[side], g_asked[i].how, static_cast<long long>(frame_count() - g_asked[i].when), g_asked[i].to & 255, g_asked[i].to >> 8);
            was[i] = static_cast<std::uint16_t>(in);
        }
    }
    float x = 0, z = 0;
    if (there && std::sscanf(there, "%llu:%f:%f", &at, &x, &z) == 3 && now >= at) {
        there = nullptr;
        Guest g(c);
        st32(g.scratch, std::bit_cast<std::uint32_t>(x)), st32(g.scratch + 4, std::bit_cast<std::uint32_t>(z));
        g.arg(0, member_record(0)), g.arg(1, g.scratch), g.call(here().put_at);
        std::fprintf(stderr, "[put] the player at %.0f %.0f in frame %llu\n", static_cast<double>(x), static_cast<double>(z), static_cast<unsigned long long>(frame_count()));
    }
    // DW4_WALK=<file of lines "x z">: after five seconds the player goes that way, 12 a picture, through whatever is there, then straight to the nearest enemies; he stands whenever ten of them
    // are within 1,500
    static std::vector<std::array<float, 2>> way;
    static std::size_t next = 0;
    static std::uint64_t last = 0;
    if (static std::FILE *file = [] { const char *name = std::getenv("DW4_WALK"); return name ? std::fopen(name, "rb") : nullptr; }(); file) {
        std::array<float, 2> p;
        while (std::fscanf(file, "%f %f", &p[0], &p[1]) == 2) way.push_back(p);
        std::fclose(file), file = nullptr;
    }
    if (way.empty() || now < 300) { last = now; return; }
    const auto at_of = [](std::uint32_t where) { return std::bit_cast<float>(ld32(where)); };
    const std::uint32_t man = character(0);
    x = at_of(man), z = at_of(man + 8);
    float best = 1e9f, best_x = x, best_z = z;
    std::uint32_t close = 0;
    for (std::uint32_t i = 255; i < kSquadsInAll; ++i) {
        const std::uint32_t s = kSquads + i * kSquadBytes, n = ld8(s + kPeople);
        const float d = n ? std::hypot(at_of(s + kPlace) - x, at_of(s + kPlace + 4) - z) : 1e9f;
        if (d < 1500) close += n;
        if (d < best) best = d, best_x = at_of(s + kPlace), best_z = at_of(s + kPlace + 4);
    }
    if (close >= 10) { next = way.size(), last = now; return; }
    for (float left = 12.0f * static_cast<float>(now - last); left > 0;) {
        const bool road = next < way.size();
        const float dx = (road ? way[next][0] : best_x) - x, dz = (road ? way[next][1] : best_z) - z, far = std::hypot(dx, dz);
        if (!road && far < 300) break;
        if (road && far <= left) x = way[next][0], z = way[next][1], left -= far, ++next;
        else x += dx / far * left, z += dz / far * left, left = 0;
    }
    last = now;
    Guest g(c);
    st32(g.scratch, std::bit_cast<std::uint32_t>(x)), st32(g.scratch + 4, std::bit_cast<std::uint32_t>(z));
    g.arg(0, member_record(0)), g.arg(1, g.scratch), g.call(here().put_at);
}

// For tests (DW4_PACE=<file>,<frames>): every so many frames of a battle a head of 16 bytes (frames since it began, the player's place, people there) and 16 bytes for each of the 510 squads, as the
// same switch writes them for Dynasty Warriors 2 itself: place / 2, people, small state, order, marks (1 not there or beaten, 4 its people are on the field, 0x40, 0x80 the game's own), the block it goes to, its target,
// when it appears, class, its army, life. What both games' armies do can be laid side by side then
void tell_pace() {
    static std::FILE *file = nullptr;
    static std::uint64_t every = 0;
    std::uint64_t &began = g_began;
    static bool asked = false;
    if (!asked) {
        asked = true;
        if (const char *e = std::getenv("DW4_PACE")) {
            const std::string s = e;
            const std::size_t k = s.rfind(',');
            every = std::strtoull(s.c_str() + k + 1, nullptr, 10), file = std::fopen(s.substr(0, k).c_str(), "wb");
        }
    }
    static const bool told = std::getenv("DW4_FELL") || std::getenv("DW4_PUT") || std::getenv("DW4_WALK");
    if (!told && (!file || !every)) return;
    bool squads = false;  // (the first one alone is not enough: with Cao Cao at Chang Ban its place is empty)
    for (std::uint32_t i = 0; i < 255 && !squads; ++i) squads = ld8(0x490CF0 + i * 0x68 + 0x50) != 0;
    const bool on = ld32(0x3626B0) && character_of(ld32(here().players)) != 0xFF && squads;
    if (!on) { began = 0; return; }
    if (!began) began = frame_count();
    if (!file || !every) return;
    if (const std::uint32_t own = character(0); ld16(own + 0x1DE) && ld16(own + 0x1E0) > 1) st16(own + 0x1DE, static_cast<std::uint16_t>(ld16(own + 0x1E0)));  // nobody beats him meanwhile
    if ((frame_count() - began) % every) return;
    const auto f = [](std::uint32_t at) { return std::bit_cast<float>(ld32(at)); };
    const std::uint32_t man = character(0);
    std::int32_t there = 0;
    for (std::uint32_t i = 0; i < people(); ++i) there += ld8(character(i) + 0x1AE) != 0xFF;
    const std::int32_t head[4] = {static_cast<std::int32_t>(frame_count() - began), static_cast<std::int32_t>(f(man)), static_cast<std::int32_t>(f(man + 8)), there};
    std::fwrite(head, 16, 1, file);
    for (std::uint32_t k = 0; k < 2; ++k)
        for (std::uint32_t i = 0; i < 255; ++i) {
            const std::uint32_t at = 0x490CF0 + (i + k * 255) * 0x68, row = ld32(0x3626B0 + 4 * k) + i * 16;
            std::uint8_t r[16]{};
            if (i < ld32(0x3626A8 + 4 * k)) {
                const std::uint16_t x = static_cast<std::uint16_t>(f(at + 0x10) / 2), z = static_cast<std::uint16_t>(f(at + 0x14) / 2), life = ld16(at + 0x3A);
                const std::uint32_t target = ld32(at), flags = ld32(at + 0x5C);
                std::memcpy(r, &x, 2), std::memcpy(r + 2, &z, 2);
                r[4] = ld8(at + 0x50), r[5] = ld8(at + 0x64), r[6] = ld8(at + 0x53);
                r[7] = static_cast<std::uint8_t>((!r[4] || flags & 0x20 ? 1 : 0) | (flags & 1 ? 4 : 0) | (flags & 0xC0));
                r[8] = ld8(at + 0x48), r[9] = ld8(at + 0x49);
                r[10] = target >= 0x490CF0 && target < 0x490CF0 + 510 * 0x68 ? static_cast<std::uint8_t>((target - 0x490CF0) / 0x68 % 255) : 255;
                r[11] = ld8(row + 12), r[12] = ld8(at + 0x54), r[13] = ld8(row + 10);
                std::memcpy(r + 14, &life, 2);
            }
            std::fwrite(r, 16, 1, file);
        }
    std::fflush(file);
}

}  // namespace dw4ce::dw2
