// What players have wished for, each with a switch that is off (or as in the original) until somebody turns it on:
//   NAMES AND LIFE    the names and life bars over people near by are always there, not only while a button is held or after a blow
//   MUSOU PAUSE       the moment in which everything stands still when a player begins a Musou attack can be left out
//   CHARGE REWARD     filling the Musou gauge by hand gives one random bonus and some life
//   SMARTER CPU       computer officers parry (their motions for it were never loaded), and those with a sword finish the string of blows they begin
//   BATTLE FIXES      slips in the tables of moves, and two in the code: below
//
// Where the first five points stand in the program was shown by the PCSX2 patches of Michael (Musou Warriors), whose list this follows; the code here is our own.
//
// The tables. A style of fighting has a move (16 bytes) and, from move 150 on, an attack (32 bytes) in two files, and a battle keeps a list of the styles it has
// loaded. A correction is written into those files where they lie in memory, only over the value the original has there, and taken back when the switch is off.

#include "dw4ce_addresses.hpp"
#include "dw4ce_clash.hpp"
#include "dw4ce_empires.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_swmoves.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <utility>

namespace dw4ce::fixes {

using namespace ps2;

namespace {
float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }

// what the two programs have at different addresses
struct Of {
    std::uint32_t shown, shown_size;   // for each player: 1, the names and bars are drawn
    std::uint32_t saved, saved_size;   // bit 0: what the player has chosen with L2, kept with his other settings
    std::uint32_t next_flags;          // what the coming step of the game shall do; the four below
    std::uint32_t styles, records;     // the list of loaded styles, up to 0x44, and what belongs to each, 0x20 bytes
    std::uint32_t use_item;            // (item, character): its effect, and its name on the screen
    std::uint32_t person_of;           // (character): the number his deeds are counted under
    std::uint32_t kill_points;         // (player, whom, attack, finished), 0: there are none
};
constexpr Of kXl{0x4F7180, 0x6B50, 0x46E67D, 0x1E2, 0x3626F4, kinds::kMoves, kinds::kMoveTable, 0x1B8560, 0x16C3C0, 0x1BF610};
constexpr Of kEmpires{0x572100, 0x7390, 0x4D7EFE, 0x30, 0x3C8134, 0x5DFD40, 0x5DFDC0, 0x1B6500, 0x169F80, 0};
bool empires_runs() { return here().views == 0x4BFB30; }
const Of &of() { return empires_runs() ? kEmpires : kXl; }

constexpr std::uint32_t kMusouBegins = 0xF0000;  // of the coming step: true Musou and Musou, first and second player. 0x300000 is a clash of two and stays
constexpr std::uint32_t kNobodyHere = 0xFF, kEndOfList = 0x44, kStyleSize = 0x20;
constexpr std::uint32_t kThingAttack = 0x60, kThingOwner = 0x4C, kGivenBy = 0x1D;  // of a thing somebody has thrown or made: its own copy of the attack, whose it is; an unused byte of the attack

// ---- the tables
enum Where : std::uint8_t { attack, move };
struct Slip {
    std::uint8_t style;
    Where where;
    std::uint16_t row;
    std::uint8_t at, size;
    std::uint32_t was, is;
    bool cpu = false;  // belongs to SMARTER CPU
};
constexpr std::uint8_t kFlags = 4, kFrom = 0xC, kTo = 0xD, kPush = 0xF, kUpAir = 0x14, kStun = 0x12, kCry = 0x16, kMakes = 0x1A;
constexpr Slip kSlips[] = {
    // Xiahou Dun: the last blow of his Musou attacks is out for 9 frames. In Dynasty Warriors 5 the same blow with the same motion has 13
    {3, attack, 215, kTo, 1, 0x18, 0x1C}, {3, attack, 216, kTo, 1, 0x18, 0x1C}, {3, attack, 217, kTo, 1, 0x18, 0x1C},
    // and the blow right before it threw a man who was in the air up once more (6), so the last one went through under him. Zhao Yun, whose Musou goes the same way, has 0 there
    {3, attack, 172, kUpAir, 1, 6, 0}, {3, attack, 181, kUpAir, 1, 6, 0}, {3, attack, 189, kUpAir, 1, 6, 0},
    // Zhang Fei: the sixth blow counted for the first half of its swing only (frames 24 to 29), then the spear went through people without hitting. It swings until frame 36
    {2, attack, 157, kTo, 1, 0x1D, 0x24},
    // The plain spear: from the second to the third blow it takes 39 frames, and whom it hits is stunned for 40 (45 and more in the other styles)
    {50, attack, 150, kStun, 1, 0x28, 0x2D}, {50, attack, 151, kStun, 1, 0x28, 0x2D}, {50, attack, 152, kStun, 1, 0x28, 0x2D},
    // The officers' spear: every blow of its Musou attacks threw people away, so the next one hit nothing. Now as with the plain spear
    {51, attack, 170, kPush, 3, 0x690C0C, 0x13001E}, {51, attack, 171, kPush, 3, 0x690C0C, 0x11001E},
    {51, attack, 174, kPush, 3, 0x690C0C, 0x13001E}, {51, attack, 175, kPush, 3, 0x690C0C, 0x11001E},
    // Third charge attacks whose last blow carries an element like everybody's, but was not marked as a charge attack, so the element never came
    {16, attack, 225, kFlags, 4, 0x00020010, 0x00020011}, {18, attack, 223, kFlags, 4, 0x00020010, 0x00020011}, {36, attack, 224, kFlags, 4, 0x00020010, 0x00020011},
    {41, attack, 223, kFlags, 4, 0x00020010, 0x00020011}, {41, attack, 228, kFlags, 4, 0x00026010, 0x00026011}, {41, attack, 233, kFlags, 4, 0x00024010, 0x00024011},
    // Zhuge Liang calls his men without a word: it asks for his third sort of cry, everybody else's for the ninth
    {10, attack, 212, kCry, 1, 3, 9}, {10, attack, 213, kCry, 1, 3, 9},
    // Zhou Yu: the second and third blow of his fourth charge attack came only when the one before had hit somebody
    {6, attack, 215, kFlags, 4, 0x00021000, 0x00020000}, {6, attack, 216, kFlags, 4, 0x00021001, 0x00020001},
    // Lu Bu: the last blow of his Musou shakes the ground like that of his true Musou, which is the same motion
    {12, attack, 172, kFlags, 4, 0x00040104, 0x00050104}, {12, attack, 172, kFrom, 2, 0x2D00, 0x2C2C}, {12, attack, 172, kMakes, 1, 0x11, 0x00},
    {12, move, 172, 0xA, 4, 0x00010001, 0x002C0022},
    // Zhang Fei and Lu Bu: their shout breaks a guard from the saddle, but not on foot
    {2, attack, 212, kFlags, 4, 0x00050000, 0x08050000}, {12, attack, 212, kFlags, 4, 0x00050000, 0x08050000},
    // The officers' sword (Empires has it right): the fourth and fifth blow were marked as charge attacks. So the computer pressed the wrong button after them
    {47, attack, 154, kFlags, 4, 0x00002001, 0x00006002, true}, {47, attack, 155, kFlags, 4, 0x00002001, 0x00002002, true},
};

std::uint32_t read(std::uint32_t at, int size) {
    std::uint32_t v = 0;
    for (int i = 0; i < size; ++i) v |= static_cast<std::uint32_t>(ld8(at + i)) << (8 * i);
    return v;
}
void write(std::uint32_t at, int size, std::uint32_t v) {
    for (int i = 0; i < size; ++i) st8(at + i, static_cast<std::uint8_t>(v >> (8 * i)));
}

struct State {
    bool names = false;                 // we had them on
    int tables = -1;                    // which switches the tables in memory go by; -1: nobody has looked
    bool loaded = false;                // the list of styles is that of a battle
    std::array<int, 2> gauge{-1, -1};   // where each player's gauge stood when he began to fill it, -1: he does not
    std::uint32_t thrower = 0;          // who has just thrown a bolt, + 1
} g;

bool logs() {
    static const bool on = std::getenv("DW4_FIXES") != nullptr;
    return on;
}

int switches() { return (settings().fixes ? 1 : 0) | (settings().smart_cpu ? 2 : 0); }

// Puts the corrections into the styles of this battle, or takes them out again
void correct_tables() {
    const Of &o = of();
    int done = 0, back = 0;
    for (std::uint32_t i = 0; i < kinds::kMostMoves; ++i) {
        const std::uint32_t style = ld8(o.styles + i), record = o.records + i * kStyleSize;
        if (style == kEndOfList) break;
        for (const Slip &s : kSlips) {
            if (s.style != style) continue;
            const std::uint32_t file = ld32(record + (s.where == attack ? 4 : 0));
            if (!file) continue;
            const std::uint32_t at = file + (s.where == attack ? (s.row - 150u) * 32u : s.row * 16u) + s.at, now = read(at, s.size);
            const bool on = s.cpu ? settings().smart_cpu : settings().fixes;
            if (on && now == s.was) write(at, s.size, s.is), ++done;
            else if (!on && now == s.is) write(at, s.size, s.was), ++back;
        }
        // DW4_TRY=<style>:<a or m>:<row>:<offset>:<size>:<value>[,...] (offset and value hexadecimal): a value of a table, to try it
        for (const char *spec = std::getenv("DW4_TRY"); spec && *spec;) {
            unsigned who = 0, row = 0, offset = 0, size = 0, value = 0;
            char kind = 0;
            if (std::sscanf(spec, "%u:%c:%u:%x:%u:%x", &who, &kind, &row, &offset, &size, &value) == 6 && who == style) {
                const std::uint32_t at = ld32(record + (kind == 'a' ? 4 : 0)) + (kind == 'a' ? (row - 150u) * 32u : row * 16u) + offset;
                std::fprintf(stderr, "[try] style %u %c %u +%X: %X -> %X\n", who, kind, row, offset, read(at, static_cast<int>(size)), value);
                write(at, static_cast<int>(size), value);
            }
            spec = std::strchr(spec, ',');
            if (spec) ++spec;
        }
    }
    g.tables = switches();
    if (done || back) std::fprintf(stderr, "[fixes] frame %llu: %d corrections made, %d taken back\n", static_cast<unsigned long long>(frame_count()), done, back);
}

int player_of(std::uint32_t number) {  // 0 or 1; -1: the computer's
    const std::uint32_t person = ld32(character(number) + 0x19C), first = empires_runs() ? 0x21Fu : ld32(0x36267C) - 4u;  // (XL 0x13DCF0, Empires 0x13E1F0)
    return person == first ? 0 : person == first + 1 ? 1 : -1;
}
}  // namespace

void forget() { g = {}; }
void loaded() { g = {}, g.loaded = ld32(here().characters) != 0; }

// The styles of a battle have just been loaded and joined
std::uint32_t styles_joined(Cpu &) {
    g.loaded = true;
    correct_tables();
    return 0;
}

// A style gets the motions for parrying only when a player has it: now everybody
std::uint32_t parry_loaded(Cpu &c) {
    if (!settings().smart_cpu) return 0;
    if (logs()) std::fprintf(stderr, "[fixes] style %u: its motions for parrying\n", c.r[empires_runs() ? 19 : 16].w[0]);
    return here().parry_wanted;
}

// The end of the routine that looks who begins a Musou attack
std::uint32_t musou_begun(Cpu &) {
    if (settings().musou_pause && (empires_runs() || !swmoves::begins_now())) return 0;
    const std::uint32_t at = of().next_flags, flags = ld32(at);
    if (logs() && flags) std::fprintf(stderr, "[fixes] frame %llu: the coming step %X\n", static_cast<unsigned long long>(frame_count()), flags);
    if (flags & kMusouBegins) {
        st32(at, flags & ~kMusouBegins);
        if (logs()) std::fprintf(stderr, "[fixes] frame %llu: no pause for %X\n", static_cast<unsigned long long>(frame_count()), flags & kMusouBegins);
    }
    return 0;
}

// Once a frame for everybody: his gauge (a0 who)
std::uint32_t gauge_moves(Cpu &c) {
    if (!settings().charge_reward) return 0;
    const std::uint32_t who = c.r[4].w[0], man = character(who);
    const int player = player_of(who);
    if (player < 0) return 0;
    const std::uint32_t motion = ld16(man + 0x40);
    int &began = g.gauge[player];
    if (motion != 0x78 && motion != 0x79 && motion != 0x7E) return began = -1, 0;
    const int most = static_cast<std::int16_t>(ld16(man + 0x1E2)), now = static_cast<std::int16_t>(ld16(man + 0x1E4)) >> 4;
    if (began == -1) began = now;
    if (began < 0 || now < most) return 0;
    const bool earned = began * 2 <= most;
    began = -2;  // once each time he fills it
    if (!earned) return 0;
    const std::uint32_t bonus = 0x11 + static_cast<std::uint32_t>((frame_count() * 2654435761ull >> 7) % 3);  // attack, defence, speed: 30 seconds each
    for (const std::uint32_t item : {0u, bonus}) {  // the first gives 50 of life
        Guest call(c);
        call.arg(0, item), call.arg(1, who);
        call.call(of().use_item);
    }
    if (logs()) std::fprintf(stderr, "[fixes] frame %llu: gauge filled from %d of %d, item %X\n", static_cast<unsigned long long>(frame_count()), began, most, bonus);
    return 0;
}

// A bolt of the orb of lightning belongs to nobody (0xFF), so whom it finished counted for nobody. It is noted in the bolt who threw it
std::uint32_t bolt_thrown(Cpu &c) { return g.thrower = c.r[6].w[0] + 1, 0; }
std::uint32_t bolt_made(Cpu &c) {
    if (!g.thrower) return 0;
    const std::uint32_t bolt = c.r[2].w[0], who = std::exchange(g.thrower, 0u);
    if (settings().fixes && bolt > 0x100000 && bolt < 0x10000000 && who <= kNobodyHere) {
        st8(bolt + kThingAttack + kGivenBy, static_cast<std::uint8_t>(who));
        if (logs()) std::fprintf(stderr, "[fixes] frame %llu: bolt %X by %u\n", static_cast<unsigned long long>(frame_count()), bolt, who - 1);
    }
    return 0;
}
// and here somebody is finished: by nobody?
std::uint32_t somebody_finished(Cpu &c) {
    const bool emp = empires_runs();
    if (!settings().fixes || c.r[20].w[0] != kNobodyHere) return 0;
    const std::uint32_t row = c.r[18].w[0], victim = c.r[19].w[0], who = ld8(row + kGivenBy);
    if (!who || (ld32(row + 4) & 0x10000000)) return 0;
    Guest call(c);
    call.arg(0, who - 1);
    const std::uint32_t person = call.call(of().person_of);
    c.r[emp ? 22 : 21].sd[0] = static_cast<std::int32_t>(person);
    const int player = player_of(who - 1);
    if (player >= 0 && of().kill_points) {
        Guest points(c);
        points.arg(0, player), points.arg(1, victim), points.arg(2, row), points.arg(3, 1);
        points.call(of().kill_points);
    }
    if (logs()) std::fprintf(stderr, "[fixes] frame %llu: %u finished by the bolt of %u, person %u, player %d\n", static_cast<unsigned long long>(frame_count()), victim, who - 1, person, player);
    return 0;
}

// Something somebody has made meets somebody (s4 the thing, a0 whose it is). The wave of a shout has a copy of the attack of its own, the same as that of a jump charge
std::uint32_t thing_hits(Cpu &c) {
    if (!settings().fixes) return 0;
    const std::uint32_t thing = c.r[20].w[0], owner = ld32(thing + kThingOwner);
    if (owner >= ld32(here().characters + 4) || owner == kNobodyHere) return 0;
    const std::uint32_t man = character(owner), at = thing + kThingAttack + kFlags;
    if (ld16(man + 0x40) == 212 && !(ld32(at) & 0x08000000) && (ld32(ld32(man + 0x60) + kFlags) & 0x08000000)) st32(at, ld32(at) | 0x08000000);
    return 0;
}

bool bars_chosen(std::uint32_t player) { return ld8(of().saved + (player & 1) * of().saved_size) & 1; }

void every_frame() {
    const Of &o = of();
    const bool battle = ld32(here().characters) != 0;
    if (settings().names && battle) {
        for (std::uint32_t i = 0; i < 2; ++i) st32(running() == Game::Empires ? empires::bars_shown(i) : o.shown + i * o.shown_size, 1);
        g.names = true;
    } else if (g.names) {
        if (battle) for (std::uint32_t i = 0; i < 2; ++i) st32(running() == Game::Empires ? empires::bars_shown(i) : o.shown + i * o.shown_size, ld8(o.saved + i * o.saved_size) & 1u);
        g.names = false;
    }
    if (g.loaded && g.tables != switches()) correct_tables();
    // a test, DW4_MOVES=<pictures>: how often each style of the computer's people has begun a parry (108, 137, 214) and the fourth to sixth blow, told every so many pictures
    static const std::uint64_t each = std::getenv("DW4_MOVES") ? std::strtoull(std::getenv("DW4_MOVES"), nullptr, 10) : 0;
    if (each && battle) {
        static std::array<std::uint16_t, 1024> last{};
        static std::array<std::array<unsigned, 512>, 64> count{};
        for (std::uint32_t i = 1, n = std::min(ld32(here().characters + 4), 1024u); i < n; ++i) {
            const std::uint32_t e = character(i), now = ld16(e + 0x40), style = ld8(e + 0x191);
            if (now != last[i] && now < 512 && style < 64) ++count[style][now];
            if (static std::vector<std::uint8_t> asked(1024); (ld32(e + 0x220) & 0x10002) == 0x10002) {
                if (!asked[i]) std::fprintf(stderr, "[ask] %llu: %u, style %u, wants to parry in move %u, life %d\n", static_cast<unsigned long long>(frame_count()), i, style, now, static_cast<std::int16_t>(ld16(e + 0x1DE)) / 16);
                asked[i] = 1;
            } else asked[i] = 0;
            last[i] = static_cast<std::uint16_t>(now);
        }
        if (frame_count() % each == 0)
            for (std::uint32_t s = 0; s < 64; ++s) {
                const auto &k = count[s];
                if (k[150] + k[108] + k[158] + k[6]) std::fprintf(stderr, "[moves] %llu style %u: guard %u, in steps %u, hit %u, parry %u %u %u, blows %u %u %u, fourth %u %u, fifth %u %u, sixth %u, charges %u %u %u %u %u %u\n", static_cast<unsigned long long>(frame_count()), s, k[6], k[7] + k[8] + k[9] + k[10], k[16], k[108], k[137], k[214],
                                                         k[150], k[151], k[152], k[153], k[154], k[155], k[156], k[157], k[158], k[159], k[160], k[161], k[162], k[164]);
            }
    }
    // a test: what the first player's horse does, every step
    static const char *horse = std::getenv("DW4_HORSE");
    if (horse && battle) {
        const std::uint32_t man = character(0), mount = ld8(man + 0x1AF);
        if (mount != kNobodyHere && mount) {
            const std::uint32_t h = character(mount);
            std::fprintf(stderr, "[horse] %llu man %u %.2f horse %u %.3f rate %.3f row %X at %.1f %.1f %.1f\n", static_cast<unsigned long long>(frame_count()), ld16(man + 0x40), ldf(man + 0x44), ld16(h + 0x40),
                         ldf(h + 0x44), ldf(h + 0x4C), ld32(h + 0x5C), ldf(h), ldf(h + 4), ldf(h + 8));
        }
    }
}

// every blow that meets somebody (a0 who, a1 whom, a2 the attack; the result is nobody's between two people). DW4_HITS=1 tells of them, a test
std::uint32_t blow_meets(Cpu &c) {
    if (clash::flies_through(c)) return c.r[31].w[0] | 1u;
    static const bool on = std::getenv("DW4_HITS") != nullptr;
    if (!on) return 0;
    const std::uint32_t who = c.r[4].w[0], whom = c.r[5].w[0], row = c.r[6].w[0], v = character(whom);
    const bool there = who != kNobodyHere;
    const std::uint32_t m = there ? character(who) : 0;
    std::fprintf(stderr, "[blow] %llu %u -> %u move %u at %.1f flags %08X power %u life %d gauge %d motion %u far %.0f%s\n", static_cast<unsigned long long>(frame_count()), who, whom, there ? ld16(m + 0x40) : 0,
                 there ? ldf(m + 0x44) : 0.0f, ld32(row + 4), ld8(row + 0xB), static_cast<std::int16_t>(ld16(v + 0x1DE)) >> 4, there ? static_cast<std::int16_t>(ld16(m + 0x1E4)) >> 4 : 0, ld16(v + 0x40),
                 there ? std::hypot(ldf(v) - ldf(m), ldf(v + 8) - ldf(m + 8)) : 0.0f, there && row == ld32(m + 0x60) ? "" : " thing");
    return 0;
}

// XL 0x19AC78, Empires 0x195BEC: v0 says whether somebody's head lies outside what the camera sees (0x103E30), then he gets neither name nor life bar. The depth is asked too, against the
// place's own distance (3,000 to 8,000), and with VIEW DISTANCE raised people are drawn beyond that. Who is out for his depth alone gets them. (sp + 0x1C0 the matrix, 0x250 the place, 0x170
// and 0x160 the borders, times w.)
std::uint32_t sign_seen(Cpu &c) {
    if (!c.r[2].w[0] || settings().level_view <= 1) return 0;
    const std::uint32_t sp = c.r[29].w[0];
    float v[4], at[4];
    for (int i = 0; i < 4; ++i) at[i] = ldf(sp + 0x250 + static_cast<std::uint32_t>(i) * 4);
    for (std::uint32_t k = 0; k < 4; ++k) v[k] = ldf(sp + 0x1C0 + k * 4) * at[0] + ldf(sp + 0x1D0 + k * 4) * at[1] + ldf(sp + 0x1E0 + k * 4) * at[2] + ldf(sp + 0x1F0 + k * 4);
    if (!(v[3] > 0)) return 0;
    for (std::uint32_t k = 0; k < 2; ++k) {
        const float a = ldf(sp + 0x170 + k * 4) * v[3], b = ldf(sp + 0x160 + k * 4) * v[3];
        if (v[k] < std::min(a, b) || v[k] > std::max(a, b)) return 0;
    }
    c.r[2].sd[0] = 0;
    return 0;
}

// XL 0x1DED38: a0 is how solid somebody shall be drawn, 0 to 0x80, and he goes there by 8 a picture. What a player rides is drawn at 0x30 while it is before him. In XL one instruction
// (0x1DEC98) makes this 0x30 and the 0x30 for "has no place among the drawn"; the second is larger with more people, and the elephant went for a number no byte holds: from nothing to
// twice as bright, over and over (the owner, 2026-12-29). Empires has two instructions for it.
std::uint32_t how_solid(Cpu &c) {
    if (c.r[4].w[0] > 0x80) c.r[4].sd[0] = 0x30;
    return 0;
}

// DEFEAT SCENES. XL 0x1A1B90: an enemy has fallen, the game has made its messages of it, v0 of them. The second one is the scene of a well-known officer; the game itself makes none
// for the commander of the other side, whose fall ends the battle. (Scenes the script of a stage asks for go another way, 0x1870F0, and stay.)
std::uint32_t defeat_told(Cpu &c) {
    if (c.r[2].w[0] != 2 || settings().defeat_scenes) return 0;
    c.r[2].sd[0] = 1;
    std::fprintf(stderr, "[fixes] frame %llu: no scene for a defeated officer\n", static_cast<unsigned long long>(frame_count()));
    return 0;
}

// XL 0x223208: a duel has been won. s1 says whether the same scene follows; without it the game goes on as with EVENTS off
std::uint32_t duel_over(Cpu &c) {
    if (!c.r[17].w[0] || settings().defeat_scenes) return 0;
    constexpr std::uint32_t kLoser = 0x58F7E0, kCommander = 0x3626AC;  // the other side's commander, his number plus one
    if (ld32(kLoser) + 1 == ld32(kCommander)) return 0;
    c.r[17].sd[0] = 0;
    std::fprintf(stderr, "[fixes] frame %llu: no scene after a duel\n", static_cast<unsigned long long>(frame_count()));
    return 0;
}

}  // namespace dw4ce::fixes
