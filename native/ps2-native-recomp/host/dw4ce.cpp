// Dynasty Warriors 4 Complete Edition: our own code inside the game's.
//
// eerecomp --probes makes the generated code call probe() in front of the instructions at the addresses it is given. native/port.sh takes
// those addresses from the HOOK lines of this file, so a hook is one line here and nothing else. A hook sees the game's registers and
// memory as they are in front of that instruction and returns 0 to go on, or the address to go on from: kReturn | address leaves the
// function the hook is in.
//
// The addresses are those of SLUS_208.12 (Xtreme Legends, USA). Everything here is off for any other program; Empires, which the Complete
// Edition starts from the main menu, has hooks of its own (dw4ce_empires.cpp).

#include "dw4ce.hpp"
#include "dw4ce_painted.hpp"
#include "dw4ce_swmoves.hpp"
#include "dw4ce_swslow.hpp"
#include "dw4ce_loot.hpp"
#include "dw4ce_gates.hpp"
#include "dw4ce_gear.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_swguards.hpp"
#include "dw4ce_silent.hpp"
#include "dw4ce_swlead.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_clash.hpp"
#include "dw4ce_command.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_swfx.hpp"
#include "dw4ce_guards.hpp"
#include "dw4ce_empires.hpp"

#include "ps2/disc.hpp"
#include "ps2/ee_live.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/programs.hpp"
#include "ps2/system.hpp"

#include <array>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#undef near
#undef far
#endif

namespace dw4ce {

using namespace ps2;

const Addresses *g_here = &kXlAddresses;

namespace {

constexpr std::uint32_t kReturn = 1u;
[[maybe_unused]] constexpr std::uint32_t kUnused = kReturn;

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }
void stf(std::uint32_t a, float v) { st32(a, std::bit_cast<std::uint32_t>(v)); }

// ---------------------------------------------------------------- the battle's tables
//
// A character (0x230 bytes): +0 x, y, z, w; +0x40 action; +0x190 flags; +0x19C kind (below 0x132: a named officer); +0x1AE its member
// record; +0x1DE health, +0x1E0 most health, both 16 bit; +0x220 the controller input it acts on.
// A member record (0x40 bytes): +0 its squad, +9 its character. A squad (0x68 bytes): +0x10 x, z; +0x4E side; +0x50 people.
// Empires has the same fields in records of 0x240 and 0x4C bytes.
constexpr std::uint32_t kFirstSquadOfSide1 = 255;
constexpr std::uint32_t kXlCharacters = 0x3623C0, kXlMemberSize = 0x40;  // for what only Xtreme Legends has: tables of two larger sizes
constexpr std::uint32_t kOfficerKinds = 0x132;

Game g_running = Game::Other;
bool g_xl = false;      // the running program is Xtreme Legends
bool g_modded = false;  // and the one build_mods.py made
// An address in the middle of a routine that a hook goes on from: native/port.sh takes these too, for the recompiler to make them places to enter
#define ENTER(address) address##u

bool roomy() { return ld32(kXlCharacters) >= 0x2000000u; }  // the tables of the build with raised limits

// The squad of a character, 0 when it has none (an empty record, a horse, an item)
std::uint32_t squad_of(std::uint32_t index) {
    const std::uint32_t e = character(index), member = member_record(ld8_wide(e + 0x1AE));
    if (ld8_wide(member + 9) != index) return 0;
    const std::uint32_t squad = ld32(member);
    return is_squad(squad) ? squad : 0;
}

// ---------------------------------------------------------------- how large the tables are
//
// The raised limits come in two sizes, and a battle keeps the one it started with. The first is the owner's 192 patch as it is: 192
// drawn, 208 people and 40 horses. The second is for more than that; there the number of a character no longer fits in the one byte the
// game has for it (numbers.txt, ld8_wide). native/mods/build_mods.py put these variables where the patch had fixed numbers; the order is
// the one of its list SIZES.
constexpr std::uint32_t kSizes = 0x7C60;
struct Sizes {
    std::uint32_t tables, drawn, drawn_a, drawn_b, models, last_model, people, characters, list, list_count, list_size, list_shift, lights, frame_down, frame_up,
        frame_1, frame_2, table_at, members_at, nodes_at, slots, slots_end, bars, bars_2, last_model_at, drawn_b_at;
};
constexpr std::uint32_t kModelSize = 0x3A0, kBarSize = 0x1E0, kBarSize2 = 0x240, kHorses = 40;
constexpr std::uint32_t kTableBase = 0x7660000, kMemberBase = 0x76C0000, kModelBase = 0x7620000;  // what the changed instructions add their variable to
constexpr std::uint32_t kModels = 0x7619DC0;  // the records of the drawn models, 0x40 bytes each
constexpr Sizes sizes(std::uint32_t number, std::uint32_t drawn, std::uint32_t most, std::uint32_t list, std::uint32_t table, std::uint32_t first_member, std::uint32_t nodes) {
    const std::uint32_t models = drawn + 22, flags = (models + 15) & ~15u;  // officers, horses and the like have the last 22
    // The bars over the heads (the buffer of 0x769018C, two parts) are for all of these: with room for the soldiers alone the last 22 were written over the list of the
    // raised limits' own memory behind it, and in the next battle nothing was free there any more (until 1.4.3, with more than 192 soldiers).
    const std::uint32_t frame_1 = 0xA0 + flags, frame_2 = frame_1 + flags, frame = (frame_2 + models * 4 + 63) & ~63u;
    return {number, drawn, drawn + 10, drawn + 16, models, models - 1, most, most + kHorses, list, list * 8, list * 8 + 4, list == 256 ? 9u : 10u, list, 0u - frame, frame,
            frame_1, frame_2, table - kTableBase, first_member - kMemberBase, nodes - kMemberBase, models * kModelSize, (models - 1) * kModelSize,
            models * (kBarSize + kBarSize2), models * kBarSize, kModels + (models - 1) * 0x40 - kModelBase, kModels + (drawn + 16) * 0x40 - kModelBase};
}
constexpr Sizes kFirstSizes = [] {
    Sizes s = sizes(1, 192, 208, 256, kTableBase, kMemberBase, kMemberBase + 0x4000);
    s.bars = 0x3C000;  // as in the patch
    return s;
}();
constexpr Sizes kSecondSizes = sizes(2, 384, 416, 512, 0x7700000, 0x7740000, 0x7748000);
static_assert(kFirstSizes.frame_up == 0x5C0 && kFirstSizes.frame_1 == 0x180 && kFirstSizes.frame_2 == 0x260 && kFirstSizes.slots == 0x307C0 && kFirstSizes.slots_end == 0x30420);
static_assert(kSecondSizes.characters % 8 == 0 && kSecondSizes.characters <= kNumbers && kSecondSizes.models <= kNumbers);

// DW4_TABLES=2: the second size with any setting. DW4_TABLES=high: also nobody but the players gets a number that fits in a byte, and no
// soldier a drawing number that does, so that a place still counting on that shows at once.
int forced_tables() {
    static const int forced = [] { const char *v = std::getenv("DW4_TABLES"); return !v ? 0 : *v == 'h' ? 3 : std::atoi(v); }();
    return forced;
}
bool second_sizes() { return ld32(kSizes) == 2; }

void set_sizes(const Sizes &s) {
    std::uint32_t words[sizeof(Sizes) / 4];
    std::memcpy(words, &s, sizeof s);
    for (std::uint32_t i = 0; i < std::size(words); ++i) st32(kSizes + i * 4, words[i]);
}

// 0x1DDAA8: before the officers are drawn they are sorted by the address of what they are made of (v1 and a1, with a small number added). For that the table of
// the bodies is still where it was, before everything it is compared with.
std::uint32_t drawn_first(Cpu &c) {
    constexpr std::uint32_t kWas = 0x5576B0;
    const auto body = [](std::uint32_t at) { return at >= kinds::kFar && at < kinds::kNear + (kinds::kMostBodies + 1) * 0x80; };
    std::uint32_t &one = c.r[3].w[0], &other = c.r[5].w[0];
    if (body(one) != body(other)) (body(one) ? one : other) = kWas;
    return 0;
}

// A state from before the lists of moves and bodies had their new place (kinds in dw4ce_addresses.hpp): they come along
void bring_kinds() {
    if (g_xl && !ld16(kinds::kRows)) figures::rows_here();
    if (g_xl) swguards::tables(false);
    // a list that was made has its end mark; its first body may be 0
    const auto made = [](std::uint32_t list) {
        for (std::uint32_t i = 0; i < 36; ++i)
            if (ld8(list + i) == 0x47) return true;
        return false;
    };
    if (!g_xl || !made(0x557280) || made(kinds::kBodies)) return;
    struct Part { std::uint32_t from, to, bytes; };
    for (const Part &p : {Part{0x557220, kinds::kShared2, 32}, {0x557240, kinds::kShared, 32}, {0x557260, kinds::kMoves, 32}, {0x557280, kinds::kBodies, 40},
                          {0x5572D0, kinds::kMoveTable, 31 * 32}, {0x5576B0, kinds::kFar, 35 * 128}, {0x558830, kinds::kNear, 35 * 128}})
        std::memcpy(g_ram + p.to, g_ram + p.from, p.bytes);
}

// A state from before there were two sizes, or the program just started
void check_sizes() {
    if (g_xl && ld32(0xFA000) == 0x000410C0u && !ld32(kSizes)) {
        set_sizes(kFirstSizes);
        st32(kSizes + offsetof(Sizes, bars_2), 0x14000);  // a battle under way has its buffers divided like that
    }
}

}  // namespace

// The main menu: whatever was remembered of a battle goes. Also when it was left with Select + Start in the middle of it, where no end of a battle is ever seen.
void battle_is_over() { far_people::forget(), hidden::forget(), far_models::forget(), objects::forget(), squads::forget(), whistle::forget(), fixes::forget(), loot::forget(), stage::forget(), force::forget(), pause::forget(), command::forget(), painted::forget(); }

namespace {

// Before a battle makes its tables
std::uint32_t battle_starts(Cpu &) {
    if (!g_modded) return 0;
    const bool second = settings().troops > 24 || settings().squad > 0 || forced_tables() >= 2;  // more people in the battle than can be drawn: they are made farther away
    set_sizes(second ? kSecondSizes : kFirstSizes);
    far_models::forget();
    playlog::battle_made();
    std::memset(g_ram + kWidePages, 0, kWideCount - kWidePages + 4); std::memset(g_ram + kWidePagesMore, 0, kWidePagesMoreSize);
    std::fprintf(stderr, "[battle] tables for %u drawn, %u people (frame %llu)\n", ld32(kSizes + 4), ld32(kSizes + offsetof(Sizes, people)), static_cast<unsigned long long>(frame_count()));
    if (second) std::memset(g_ram + kMemberBase + kSecondSizes.members_at, 0, kSecondSizes.nodes_at - kSecondSizes.members_at + kSecondSizes.people * 0x18);
    return 0;
}

// The list of free members is made: 255 means nobody, and 256 has the low byte of the first player
std::uint32_t member_made(Cpu &c) {
    if (!g_modded || !second_sizes()) return 0;
    const std::uint32_t i = c.r[17].w[0], node = c.r[16].w[0], member = kMemberBase + kSecondSizes.members_at + i * kXlMemberSize;
    if (i < (forced_tables() == 3 ? 2u : 255u) || i > 256) return 0;
    st8_wide(member + 9, i == kNobody ? 0 : i);  // no record may look like the one of nobody
    st32(node + 0x10, member);
    st8_wide(node + 0x14, i);
    return ENTER(0x16BB30);
}

// The search for a free drawing number for a soldier starts
std::uint32_t model_wanted(Cpu &c) {
    if (g_modded && second_sizes() && forced_tables() == 3) set32(c.r[6], 257);
    return 0;
}

// A drawn model forgets whom it touched: the words after the first four (the patch clears those)
void forget_pairs(std::uint32_t record) {
    if (g_modded && second_sizes())
        for (std::uint32_t k = 4; k * 64 < kSecondSizes.models; ++k) st64(record + 0x20 + k * 0x10000, 0);
}
std::uint32_t pairs_cleared_s3(Cpu &c) { return forget_pairs(c.r[19].w[0]), 0; }
std::uint32_t pairs_cleared_s2(Cpu &c) { return forget_pairs(c.r[18].w[0]), 0; }

// ---------------------------------------------------------------- the test pilot
//
// DW4_PILOT=1 plays by itself, for unattended tests: it goes to the nearest enemy (officers first) and attacks; when no enemy is
// near it moves the character next to the next enemy squad. DW4_PILOT_STRONG=1 also keeps the player's health full and makes enemies
// fall at the first hit, so a battle reaches its end. While the player has no control (menus, events, results) it presses Up and Cross.
struct Pilot {
    bool on = false, strong = false, weak = false, menus = true, yes = false;  // yes (DW4_PILOT_YES): also Left, which is YES in the questions about saving
    std::uint64_t last_control = 0, last_report = 0, control_frames = 0;
    std::uint32_t target = 0, target_ticks = 0;
    std::uint32_t tick = 0, warps = 0, last_squad = 0, same_squad = 0, nobody = 0, searched = 0;
    bool in_battle = false;
    std::uint64_t menus_from = 0, ended = 0, battle_started = 0;  // DW4_PILOT_FROM: the frame its menu presses start at
    std::uint32_t battles = 0, stop_after = 0;                    // DW4_PILOT_BATTLES: stop when so many battles are over
    std::uint64_t hunt_after = 0;                                 // DW4_PILOT_HUNT: after so many frames of a battle go for the commander
};
Pilot g_pilot;

// Empires' own officers, the ones players make among them, come behind the soldiers
bool officer(std::uint32_t e) { return ld32(e + 0x19C) < kOfficerKinds || (g_running == Game::Empires && ld32(e + 0x19C) >= 0x200); }

bool is_down(std::uint32_t e) {
    const int action = static_cast<std::int16_t>(ld16(e + 0x40));
    return (action >= 0x25 && action < 0x31) || (action >= 0x67 && action < 0x6B) || action == 0x74;
}

void place(std::uint32_t e, float x, float y, float z) {
    const std::uint32_t horse = ld8_wide(e + 0x1AF);  // he sits where his horse is
    for (const std::uint32_t who : {e, horse != kNobody ? character(horse) : e})
        for (const std::uint32_t at : {0x00u, 0x10u, 0x90u}) {
            stf(who + at, x);
            stf(who + at + 4, y);
            stf(who + at + 8, z);
        }
}

// DW4_PILOT_SPOTS=<x>:<y>:<z>,...: when every enemy is beaten and the battle still goes on, something has to be found (the Imperial Seal, in
// the last of four crates), or in Empires bases have to be taken, each linked to one that is ours. The player goes to these places in turn, strikes at the middle from four sides and runs through it.
bool pilot_search(std::uint32_t e, std::uint32_t pad, bool enemy_near) {
    static const std::vector<std::array<float, 3>> spots = [] {
        std::vector<std::array<float, 3>> out;
        const char *c = std::getenv("DW4_PILOT_SPOTS");
        std::array<float, 3> at{};
        for (int used = 0; c && std::sscanf(c, "%f:%f:%f%n", &at[0], &at[1], &at[2], &used) == 3; ++c) {
            out.push_back(at);
            c += used;
            if (*c != ',') break;
        }
        return out;
    }();
    Pilot &p = g_pilot;
    if (spots.empty() || enemy_near || p.nobody < 5) return false;
    constexpr std::uint32_t kStay = 100;  // frames for one side: three strikes, wait for the last to end, run
    const std::uint32_t side = p.searched / kStay % 4, at = p.searched % kStay, n = p.searched / (4 * kStay);
    const std::array<float, 3> &spot = spots[n % spots.size()];
    const std::int16_t dx[4] = {127, 0, -127, 0}, dz[4] = {0, 127, 0, -127};
    const float away = std::array{1.6f, 1.0f, 2.2f}[n / spots.size() % 3];  // another distance every time round
    if (at == 0) place(e, spot[0] - static_cast<float>(dx[side]) * away, spot[1], spot[2] - static_cast<float>(dz[side]) * away);
    if (p.searched % (4 * kStay) == 0) std::fprintf(stderr, "[pilot] frame %llu: searching at %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), spot[0], spot[2]);
    ++p.searched;
    const bool push = at < 12 || at >= 66;
    // measured: here the first value of the stick moves the player along -z and the second along +x; should the camera change that, the later
    // rounds try the other three quarter turns
    const std::uint32_t way = (side + 1 + n / spots.size()) % 4;
    st16(pad + 4, push ? static_cast<std::uint16_t>(dx[way]) : 0);
    st16(pad + 6, push ? static_cast<std::uint16_t>(dz[way]) : 0);
    st32(pad, at >= 8 && at < 40 && at % 12 < 3 ? 0x1001u : 0u);
    return true;
}

void pilot_play(std::uint32_t e, std::uint32_t pad) {
    Pilot &p = g_pilot;
    ++p.tick;
    const std::uint32_t mine = squad_of(0);
    if (!mine) return;
    const std::uint32_t side = ld8(mine + 0x4E);
    const float x = ldf(e), y = ldf(e + 4), z = ldf(e + 8);
    // DW4_PILOT_WEAK=1: the next hit is the last one, to see a battle lost
    if (p.weak && static_cast<std::int16_t>(ld16(e + 0x1DE)) > 1) st16(e + 0x1DE, 1);
    if (p.strong) st16(e + 0x1DE, ld16(e + 0x1E0) > 1 ? ld16(e + 0x1E0) : 0x800);
    // the first squad of each side is its commander's
    std::uint32_t commander = here().squads + (side == 0 ? kFirstSquadOfSide1 * kSquadSize : 0u);
    if (g_running == Game::Empires && !ld8(commander + 0x50)) commander += kSquadSize;
    static const char *whom = std::getenv("DW4_PILOT_WHOM");  // so many squads behind the commander's: another officer
    if (whom) commander += static_cast<std::uint32_t>(std::strtoul(whom, nullptr, 10)) * kSquadSize;
    const bool hunt = p.hunt_after && p.control_frames > p.hunt_after && ld32(commander) && ld8(commander + 0x50) && ld8(commander + 0x4E) != side;
    if (hunt && p.tick % 120 == 0) {
        const float dx = ldf(commander + 0x10) - x, dz = ldf(commander + 0x14) - z;
        if (dx * dx + dz * dz > 1500.0f * 1500.0f) {
            place(e, ldf(commander + 0x10) + 100.0f, y, ldf(commander + 0x14) + 100.0f);
            ++p.warps;
            return;
        }
    }
    std::uint32_t best = 0;
    float best_score = 1e30f, best_distance = 0;
    unsigned enemies = 0;
    for (std::uint32_t i = 1; i < people(); ++i) {
        const std::uint32_t squad = squad_of(i), o = character(i);
        const float dx = ldf(o) - x, dz = ldf(o + 8) - z, d = dx * dx + dz * dz;
        // the garrisons of bases in Empires: only where he was sent to take one
        const bool garrison = g_running == Game::Empires && squad >= here().squads + kGarrisons * kSquadSize;
        if (garrison && !(std::getenv("DW4_PILOT_SPOTS") && d < 1500.0f * 1500.0f)) continue;
        if (!squad || ld8(squad + 0x4E) == side || static_cast<std::int16_t>(ld16(o + 0x1DE)) <= 0 || is_down(o)) continue;
        ++enemies;
        const float score = hunt && squad == commander ? d * 0.0001f : officer(o) ? d * 0.04f : d;
        if (score < best_score) best_score = score, best = o, best_distance = d;
    }
    const float reach = std::sqrt(best_distance);
    if (best == p.target) ++p.target_ticks;
    else p.target = best, p.target_ticks = 0;
    if (pilot_search(e, pad, best && reach < 2500.0f)) {
    } else if (best && reach < 2500.0f) {
        if (p.target_ticks > 600 && p.target_ticks % 240 == 0) place(e, ldf(best) + 60.0f, ldf(best + 4), ldf(best + 8)), ++p.warps;  // out of reach on a wall or behind a gate
        else if (reach > 900.0f && p.tick % 240 == 0) place(e, ldf(best) + 150.0f, ldf(best + 4), ldf(best + 8) + 150.0f), ++p.warps;  // stuck behind a wall
        const float dx = ldf(best) - x, dz = ldf(best + 8) - z, d = std::max(reach, 1.0f);
        st16(pad + 4, static_cast<std::uint16_t>(static_cast<std::int16_t>(dx / d * 127.0f)));
        st16(pad + 6, static_cast<std::uint16_t>(static_cast<std::int16_t>(dz / d * 127.0f)));
        std::uint32_t buttons = 0;
        if (reach < 400.0f) {
            if (p.strong && static_cast<std::int16_t>(ld16(best + 0x1DE)) > 1) st16(best + 0x1DE, 1);
            const std::uint32_t beat = p.tick % 8, combo = p.tick / 8 % 7;
            if (beat < 3) buttons = combo == 4 ? 0x2002u : combo == 6 ? 0u : 0x1001u;
            if (p.tick % 1200 < 200 && ld16(e + 0x1E4) >= ld16(e + 0x1E2) * 16u) buttons = 0x4004u;
        }
        st32(pad, buttons);
    } else if (p.tick % 60 == 0) {
        // nobody near: next to the nearest enemy squad still on the map (another one when this one keeps being empty)
        std::uint32_t to = 0;
        float near = 1e30f;
        for (std::uint32_t i = 0; i < (g_running == Game::Empires ? kGarrisons : kSquadCount); ++i) {
            const std::uint32_t s = here().squads + i * kSquadSize;
            if (!ld32(s) || !ld8(s + 0x50) || ld8(s + 0x4E) == side || ld8(s + 0x4E) > 3) continue;
            if (s == p.last_squad && p.same_squad > 4) continue;
            const float dx = ldf(s + 0x10) - x, dz = ldf(s + 0x14) - z, d = dx * dx + dz * dz;
            if (d < near) near = d, to = s;
        }
        p.nobody = to ? 0 : p.nobody + 1;
        if (to) {
            p.same_squad = to == p.last_squad ? p.same_squad + 1 : 0;
            p.last_squad = to;
            place(e, ldf(to + 0x10) + 100.0f, y, ldf(to + 0x14) + 100.0f);
            ++p.warps;
        }
    }
    if (frame_count() - p.last_report >= 900) {
        p.last_report = frame_count();
        unsigned squads[2] = {}, people[2] = {};
        for (std::uint32_t i = 0; i < kSquadCount; ++i) {
            const std::uint32_t s = here().squads + i * kSquadSize;
            if (!ld32(s) || !ld8(s + 0x50) || ld8(s + 0x4E) > 3) continue;
            const unsigned k = ld8(s + 0x4E) != side;
            ++squads[k], people[k] += ld8(s + 0x50);
        }
        std::fprintf(stderr, "[pilot] frame %llu at %.0f %.0f %.0f health %u, %u enemies near, squads %u/%u people %u/%u, moved %u times, %s\n",
                     static_cast<unsigned long long>(frame_count()), x, y, z, ld16(e + 0x1DE), enemies, squads[0], squads[1], people[0], people[1], p.warps, crowd::morale_report().c_str());
    }
}

// How often the game itself has moved on. A frame of ours is one refresh of the console's screen; when the console's processor does not finish
// its work within one, the game skips a refresh and the battle runs in slow motion although the picture still comes 60 times a second.
std::uint64_t g_updates = 0;
struct { std::uint64_t last = 0, moves = 0, refreshes = 0; } g_speed;  // for the title; a pause or an event is not slowness

}  // namespace

// The game has just read the controller of a player who is in control (s0 the character, s1 the input, s2 the player record)
std::uint32_t player_input(Cpu &c) {
    static const bool say = std::getenv("DW4_TRACE_INPUT") != nullptr;
    static std::uint32_t last[2];
    if (const std::uint32_t who = c.r[16].w[0] == character(0) ? 0 : 1, in = ld32(c.r[17].w[0]); say && last[who] != in) {
        std::fprintf(stderr, "[input] frame %llu: character %X (%X, %X), player %u: %08X\n", static_cast<unsigned long long>(frame_count()), c.r[16].w[0], character(0), character(1), ld8(c.r[18].w[0]), in);
        last[who] = in;
    }
    camera::input(c, c.r[16].w[0], ld32(c.r[17].w[0]) & 0x10, ld32(c.r[17].w[0]) & 0x10000, ld8(c.r[18].w[0] + 4));  // L1: bit 4 just now, bit 16 still
    whistle::input(c, c.r[16].w[0], c.r[17].w[0], c.r[18].w[0]);
    if (c.r[16].w[0] != character(0)) return 0;
    ++g_updates;
    if (const std::uint64_t gap = frame_count() - g_speed.last; gap <= 6) ++g_speed.moves, g_speed.refreshes += gap;
    g_speed.last = frame_count();
    if (!g_pilot.on) return 0;
    Pilot &p = g_pilot;
    if (!p.in_battle) {
        p.in_battle = true;
        p.battle_started = frame_count();
        p.control_frames = 0;
        p.ended = 0;
        std::fprintf(stderr, "[pilot] frame %llu: in control\n", static_cast<unsigned long long>(frame_count()));
    }
    p.last_control = frame_count();
    ++p.control_frames;
    pilot_play(c.r[16].w[0], c.r[17].w[0]);
    return 0;
}

// The processor time of every thread of the program so far, in ms.

std::vector<std::pair<std::uint32_t, double>> thread_times() {
    std::vector<std::pair<std::uint32_t, double>> out;
#ifdef _WIN32
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 t{};
    t.dwSize = sizeof t;
    for (BOOL ok = Thread32First(all, &t); ok; ok = Thread32Next(all, &t)) {
        if (t.th32OwnerProcessID != GetCurrentProcessId()) continue;
        const HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, t.th32ThreadID);
        FILETIME a, b, k, u;
        if (h && GetThreadTimes(h, &a, &b, &k, &u)) {
            const auto ms = [](FILETIME f) { return static_cast<double>((static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e4; };
            out.emplace_back(t.th32ThreadID, ms(k) + ms(u));
        }
        if (h) CloseHandle(h);
    }
    CloseHandle(all);
#endif
    return out;
}

void game_moves(std::uint64_t &moves, std::uint64_t &last) { moves = g_updates, last = g_speed.last; }

namespace {

// DW4_CLOCK=<from>:<to>: how long the frames between two frames took, and how many of them the game moved on in. The clock on the wall says how it feels; the processor time of the
// emulation thread hardly changes when other programs keep the PC busy, so two builds can be compared by it.
void clock_frames() {
    static const char *spec = std::getenv("DW4_CLOCK");
    if (!spec) return;
    static const std::uint64_t from = std::strtoull(spec, nullptr, 10), to = [] { const char *c = std::strchr(spec, ':'); return c ? std::strtoull(c + 1, nullptr, 10) : 0ull; }();
    static std::vector<double> times;
    static std::vector<std::pair<std::uint64_t, double>> slow;
    static std::chrono::steady_clock::time_point last;
    static double busy = 0;
    static std::uint64_t updates = 0;
    static std::vector<std::pair<std::uint32_t, double>> before;
    const auto cpu = [] {
#ifdef _WIN32
        FILETIME a, b, k, u;
        GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u);
        const auto ms = [](FILETIME t) { return static_cast<double>((static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 1e4; };
        return ms(k) + ms(u);
#else
        return 0.0;
#endif
    };
    const std::uint64_t f = frames_run();
    if (f < from || f > to) return;
    const auto now = std::chrono::steady_clock::now();
    static std::uint64_t loops = 0;  // pictures the game itself has made: it uses its two buffers in turn (0x70003FF0)
    static std::uint32_t parity = 2;
    static std::string line;
    if (const std::uint32_t now = ld32(0x70003FF0) & 1u; f >= from && f <= to) line += now != parity ? '#' : '.', loops += now != parity, parity = now;
    if (f == to) std::fprintf(stderr, "[clock] the game made %llu pictures of its own: %s\n", static_cast<unsigned long long>(loops), line.c_str());
    if (f == from) busy = cpu(), before = thread_times(), updates = g_updates;
    else times.push_back(std::chrono::duration<double, std::milli>(now - last).count());
    if (f != from && times.back() > 25.0 && slow.size() < 12) slow.emplace_back(f, times.back());
    last = now;
    if (f != to || times.empty()) return;
    busy = cpu() - busy;
    double all = 0;
    for (double t : times) all += t;
    std::sort(times.begin(), times.end());
    const auto part = [](double q) { return times[std::min(times.size() - 1, static_cast<std::size_t>(q * static_cast<double>(times.size())))]; };
    std::fprintf(stderr, "[clock] frames %llu to %llu: %.0f a second, %.2f ms a frame (half below %.2f, 99 of 100 below %.2f, longest %.1f), emulation thread busy %.2f ms a frame\n",
                 static_cast<unsigned long long>(from), static_cast<unsigned long long>(to), 1000.0 * static_cast<double>(times.size()) / all, all / static_cast<double>(times.size()),
                 part(0.5), part(0.99), times.back(), busy / static_cast<double>(times.size()));
    std::fprintf(stderr, "[clock] the game moved on %llu times in %llu refreshes: %.0f %% of full speed\n", static_cast<unsigned long long>(g_updates - updates),
                 static_cast<unsigned long long>(to - from), 100.0 * static_cast<double>(g_updates - updates) / static_cast<double>(to - from));
    std::vector<double> used;
    for (const auto &[id, ms] : thread_times()) {
        double was = 0;
        for (const auto &[old, then] : before) if (old == id) was = then;
        used.push_back((ms - was) / static_cast<double>(times.size()));
    }
    std::sort(used.rbegin(), used.rend());
    std::fprintf(stderr, "[clock] threads by processor time, ms a frame:");
    for (std::size_t i = 0; i < used.size() && i < 6; ++i) std::fprintf(stderr, " %.2f", used[i]);
    std::fprintf(stderr, "\n");
    if (!slow.empty()) {
        std::fprintf(stderr, "[clock] frames of more than 25 ms:");
        for (const auto &[at, ms] : slow) std::fprintf(stderr, " %llu (%.0f)", static_cast<unsigned long long>(at), ms);
        std::fprintf(stderr, "\n");
    }
}

void pilot_menus() {
    Pilot &p = g_pilot;
    const std::uint64_t idle = frame_count() - p.last_control;
    if (p.in_battle && idle == 1500) {
        // events of a battle are shorter than this, or they are skipped by the presses below
        ++p.battles;
        std::fprintf(stderr, "[pilot] frame %llu: battle %u over after %llu frames, player health %u\n", static_cast<unsigned long long>(frame_count()), p.battles,
                     static_cast<unsigned long long>(p.last_control - p.battle_started), ld16(character(0) + 0x1DE));
        p.in_battle = false;
        p.ended = frame_count();
    }
    if ((p.in_battle || p.ended) && idle % 60 == 30 && idle < 3600) {
        std::vector<std::uint64_t> &wanted = g_options.frame_capture_frames;  // in order: they are looked up by halves
        wanted.insert(std::upper_bound(wanted.begin(), wanted.end(), frame_count() + 1), frame_count() + 1);
    }  // events and results
    if (p.ended && p.stop_after && p.battles >= p.stop_after && frame_count() > p.ended + 600) halt("the pilot's battles are over");
    if (!p.menus || frame_count() < p.menus_from) return;
    std::uint16_t buttons = 0;
    if (idle > 90) {
        const std::uint64_t beat = idle % 80;
        const std::uint64_t slow = idle > 3000 ? idle % 400 : 400;
        if (slow < 240) {  // out of a page of the preparation menu, which only Triangle leaves, and slowly to its START
            if (slow < 5 || (slow >= 60 && slow < 65)) buttons = 1u << 12;       // triangle
            else if (slow >= 160 && slow < 165) buttons = 1u << 4;               // up
            else if (slow >= 200 && slow < 205) buttons = 1u << 14;              // cross
        }
        else if (beat < 5) buttons = 1u << 4;                // up
        else if (p.yes && beat >= 20 && beat < 25) buttons = 1u << 7;  // left
        else if (beat >= 40 && beat < 45) buttons = 1u << 14;  // cross
    }
    set_pad_buttons(buttons, 0);
}

// ---------------------------------------------------------------- the raised limits
//
// native/mods/build_mods.py puts the new code into the program (core.elf) and leaves the levels to the settings block below; the
// addresses must match that script. With every setting at its original value the game runs its original instructions.
constexpr std::uint32_t kVars = 0x7C00;
constexpr std::uint32_t kLevelFactor = 0xFA7F0, kTroopFactor = 0xFA8F0, kRangeVars = 0x76D0000, kFormation = 0x6200000;

struct Applied {
    bool level = false, troop = false, squad = false;
};
Applied g_applied;

// Writes the settings to where the game's code reads them. Every frame: a loaded state brings the memory of its own time along.
void apply_settings() {
    const Settings &s = settings();
    g_modded = ld32(0xFA000) == 0x000410C0u && ld32(kRangeVars + 0x20) == 0x4A742400u;
    if (!g_modded) return;
    // The console's processor cannot finish a frame with 192 soldiers in time, and the game then runs at half speed. 150 % was enough for the
    // scenes measured. The program from the disc (dw4xl) keeps the console's speed.
    // DW4_SPEED_AT=<from>:<to>:<percent>: another speed between two frames. runs/vanilla.sh makes a battle load in as many frames as from the disc with it.
    static const std::array<unsigned, 3> other = [] {
        std::array<unsigned, 3> v{};
        if (const char *e = std::getenv("DW4_SPEED_AT")) std::sscanf(e, "%u:%u:%u", &v[0], &v[1], &v[2]);
        return v;
    }();
    set_ee_speed(other[2] && frame_count() >= other[0] && frame_count() < other[1] ? static_cast<int>(other[2]) : ee_percent(film_plays() ? 1 : s.power));  // (in a film the game mostly waits: with more power it waited four times as hard, and an older PC came to 12 pictures a second)
    const bool more = s.troops > 24, big = s.squad > 0, full = more || big || s.troop_view > 1;
    const bool second = second_sizes();
    set_sound_limiter(full);
    set_endless_crowd(full);
    const int troops = std::min<int>(s.troops, static_cast<int>(second ? forced_tables() == 3 ? 120u : kSecondSizes.drawn : kFirstSizes.drawn));
    st32(kVars + 0x00, static_cast<std::uint32_t>(std::max(troops, 0x18)));
    st32(kVars + 0x04, static_cast<std::uint32_t>(std::max(troops, 0x1A)));
    st32(kVars + 0x08, static_cast<std::uint32_t>(std::max(troops, 0x18)));
    // the room for soldiers: 2 players one side, 1 player, 2 players both sides, 1 player both sides
    if (forced_tables() == 3 && second) {
        st32(kVars + 0x0C, 72), st32(kVars + 0x10, 144), st32(kVars + 0x14, 96), st32(kVars + 0x18, 144);  // fewer numbers are given out
    } else {
        // Only people in the picture take one of the places for drawing, so there are twice as many in the battle: those behind the player stay,
        // and squads are made farther away. A battle with the first tables has room for 208.
        const std::uint32_t room = second ? static_cast<std::uint32_t>(std::clamp(2 * s.troops + 20, 200, 404)) : 200;
        st32(kVars + 0x0C, full ? room * 104 / 200 : 0x40);
        st32(kVars + 0x10, full ? room : 0x60);
        st32(kVars + 0x14, full ? room * 130 / 200 : 0x50);
        st32(kVars + 0x18, full ? room : 0x80);
    }
    st32(kVars + 0x1C, static_cast<std::uint32_t>(big ? s.squad : 6));
    const float r2 = static_cast<float>(s.troop_view * s.troop_view);
    stf(kVars + 0x20, 9000200.0f * r2);
    stf(kVars + 0x24, 9000000.0f * r2);
    st16(kVars + 0x40, big);
    st16(kVars + 0x42, s.crowded);
    st16(kVars + 0x44, big || s.crowded);
    stf(kLevelFactor, static_cast<float>(s.level_view));
    stf(kTroopFactor, static_cast<float>(people_view()));
    g_applied.level = s.level_view > 1;
    g_applied.troop = s.troop_view > 1;
    g_applied.squad = big;
    // The places of a large squad on the march: the original's five are 50 apart, which twenty people never get to
    if (big)
        for (const auto &[place, x, z] : {std::tuple{5u, 225.0f, 50.0f}, {6u, -225.0f, 50.0f}, {9u, 100.0f, -50.0f}, {10u, -100.0f, -50.0f}})
            stf(kFormation + place * 16, x), stf(kFormation + place * 16 + 8, z);
}

// The places where the new code takes over. A hook on a jal does what its delay slot does and sets the return address.
void set(Cpu &c, int reg, std::uint32_t value) { c.r[reg].sd[0] = static_cast<std::int32_t>(value); }
std::uint32_t enter(Cpu &c, std::uint32_t at, std::uint32_t target) {
    set(c, 31, at + 8);
    return target;
}

// An attack is about to turn (s0 who attacks, a0 what kind of attack it is). Xtreme Legends looks for somebody it hits close by (+0x1C4 the distance,
// +0x1C8 the direction) and turns there; only without one it follows the stick (+0x228, 2 pi: not held). Empires does the same in the other order, 0x1BD5F0:
// the stick first. With TURN LOCK off it is Empires' order, for everybody as there.
std::uint32_t attack_turns(Cpu &c) {
    const std::uint32_t man = c.r[16].w[0], stick = ld32(man + 0x228);
    static const bool tell = std::getenv("DW4_TURNS") != nullptr;  // for tests: every such moment of the player
    if (tell && man == character(0))
        std::fprintf(stderr, "[turn] frame %llu: kind %X, stick %.2f, enemy at %.0f in direction %.2f, faces %.2f, turn lock %s\n", static_cast<unsigned long long>(frame_count()), c.r[4].w[0],
                     static_cast<double>(std::bit_cast<float>(stick)), static_cast<double>(std::bit_cast<float>(ld32(man + 0x1C4))), static_cast<double>(std::bit_cast<float>(ld32(man + 0x1C8))), static_cast<double>(std::bit_cast<float>(ld32(man + 0x84))), settings().turn_lock ? "on" : "off");
    if (settings().turn_lock || c.r[4].w[0] & 0x80) return 0;
    if (stick == 0x40C90FDBu) return 0;
    st32(man + 0x7C, stick);
    return ENTER(0x1C00D0);
}

std::uint32_t fog_far(Cpu &c) {
    if (float far; c.r[31].w[0] == 0x18E0DC && steady::land_far(c.r[4].w[0], far)) return c.f[0] = std::bit_cast<std::uint32_t>(far), 1u | 0x18E0DC;
    return g_applied.level ? 0xFA000u : 0u;
}
std::uint32_t level_matrices(Cpu &c) {
    camera::land(c.r[16].w[0], 0x4EA9A0, 0x4EA920);
    if (!g_applied.level) return 0;
    set(c, 4, c.r[4].w[0] - 0x56A0u);
    return enter(c, 0x18DEC8, 0xFA2D8);
}
std::uint32_t camera_matrices(Cpu &c) {
    camera::raise(c, c.r[16].w[0]);
    if (!g_applied.level) return 0;
    c.r[4].d[0] = c.r[16].d[0];
    return enter(c, 0x139244, 0xFA348);
}
std::uint32_t camera_made(Cpu &c) { return camera::view_made(c, c.r[16].w[0]), 0; }  // 0x13924C, behind that call
std::uint32_t fog_curve_menu(Cpu &c) {
    steady::view_begins(3);
    if (!g_applied.level) return 0;
    set(c, 4, 3);
    return enter(c, 0x12C95C, 0xFA12C);
}
// The fog of a view, 36 bytes for each: how much of a thing's own colour is left where it begins and at the end (255: all), where it begins, how far one sees, ..., its colour
constexpr std::uint32_t kFog = 0x490C10, kFogSize = 36;
void tell_fog(std::uint32_t view) {  // DW4_FOG=1: whenever it changes, for tests
    static const bool on = std::getenv("DW4_FOG") != nullptr;
    static std::array<std::uint32_t, 5> told[8]{};
    if (view > 7) return;
    if (static const char *end = std::getenv("DW4_FOG_END"); end && ldf(kFog + view * kFogSize + 12) > static_cast<float>(std::atof(end)))  // tests: the fog is complete there already
        stf(kFog + view * kFogSize + 8, static_cast<float>(std::atof(end)) * 0.27f), stf(kFog + view * kFogSize + 12, static_cast<float>(std::atof(end)));
    if (!on) return;
    const std::uint32_t at = kFog + view * kFogSize, man = character(0);
    const std::array<std::uint32_t, 5> now{ld32(at), ld32(at + 4), ld32(at + 8), ld32(at + 12), ld32(at + 32) & 0xFFFFFF};
    if (now == told[view]) return;
    told[view] = now;
    std::fprintf(stderr, "[fog] frame %llu stage %u view %u: left %.0f to %.0f from %.0f to %.0f, colour %u %u %u; the player at %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), ld8(0x362300), view, static_cast<double>(ldf(at)),
                 static_cast<double>(ldf(at + 4)), static_cast<double>(ldf(at + 8)), static_cast<double>(ldf(at + 12)), now[4] & 255, (now[4] >> 8) & 255, now[4] >> 16, man ? static_cast<double>(ldf(man + 0xF0)) : 0.0, man ? static_cast<double>(ldf(man + 0xF8)) : 0.0);
}
std::uint32_t fog_curve_view(Cpu &c) {
    tell_fog(c.r[4].w[0] < 8 ? c.r[16].w[0] : 0);
    steady::view_begins(c.r[16].w[0]);
    if (!g_applied.level) return 0;
    c.r[4].d[0] = c.r[16].d[0];
    return enter(c, 0x12CAA4, 0xFA12C);
}
void tell_beyond(Cpu &c, std::uint32_t view) {  // DW4_FOG=1: how many are drawn beyond the fog, and how far the farthest is
    static const bool tell = std::getenv("DW4_FOG") != nullptr;
    if (!tell) return;
    static std::uint64_t frame = 0;
    static int n = 0;
    static float most = 0;
    if (frame != frame_count()) {
        if (n) std::fprintf(stderr, "[fog] beyond %d in frame %llu, the farthest at %.0f\n", n, static_cast<unsigned long long>(frame), static_cast<double>(most));
        frame = frame_count(), n = 0, most = 0;
    }
    const float away = std::bit_cast<float>(c.f[21]), ends = ldf(kFog + view * kFogSize + 12) * static_cast<float>(settings().level_view), x = std::bit_cast<float>(ld32(c.r[16].w[0]));
    if (away > ends && away < ends * static_cast<float>(settings().troop_view) && std::fabs(x) < std::bit_cast<float>(c.f[23])) ++n, most = std::max(most, away);
}
// Behind a question for somebody who is drawn already the game comes back to one of these; the others ask for somebody who could be
bool stays(std::uint32_t back) { return back < 0x1CE400 || back > 0x1CE640; }
std::uint32_t troop_far_a(Cpu &c) {
    if (steady::person_far(c, c.r[18].w[0], c.r[29].w[0] + 0x50, true)) return ENTER(0x1CC9FC);
    if (!g_applied.troop) return 0;
    tell_beyond(c, c.r[18].w[0]);
    c.r[4].d[0] = c.r[18].d[0];
    return enter(c, 0x1CC9F4, 0xFA800);
}
std::uint32_t troop_far_b(Cpu &c) {
    if (steady::person_far(c, c.r[17].w[0], c.r[29].w[0] + 0x40, stays(ld32(c.r[29].w[0] + 0x30)))) return ENTER(0x1CCB64);
    if (!g_applied.troop) return 0;
    tell_beyond(c, c.r[17].w[0]);
    c.r[4].d[0] = c.r[17].d[0];
    return enter(c, 0x1CCB5C, 0xFA800);
}
std::uint32_t squad_people(Cpu &) { return g_applied.squad ? 0x6001000u : 0u; }
std::uint32_t squad_free_members(Cpu &c) {
    if (!g_applied.squad) return 0;
    st32(c.r[29].w[0] + 0xB8, c.r[2].w[0]);
    return 0x6001050;
}

// A battle saved from its pause menu keeps a record of 24 bytes for each squad (0x168B70 writes it, 0x168690 reads it), with 4 bits for the
// people and 12 for their health together: 20 people came back as 4. Six bits of the record's last byte are never used by the game. They take
// what does not fit: 101, bit 4 of the people, bits 12 and 13 of the health. The original game ignores them.
constexpr std::uint32_t kPeople = 0x50, kHealth = 0x3A, kLeaderHealth = 0x38, kFullHealth = 0x3C, kSpare = 0x17;

struct SquadPlan {
    int people = 0;         // in the original game
    bool ordinary = false;  // the squads the squad size is for, as in the code at 0x6001000
};
SquadPlan squad_plan(std::uint32_t squad) {
    const std::uint32_t side = ld8(squad + 0x4E) & 1, number = ld8(squad + 0x4F);
    const std::uint32_t kind = ld8(ld32(here().squad_kinds + side * 4) + number * 16), plan = ld32(here().squad_plans + side * 4) + kind * 12;
    const int people = ld8(plan + 6), type = ld8(plan + 7), group = ld8(plan + 8);
    return {people, (type == 6 || type == 7) && group >= 1 && group <= 3 && people >= 2 && people <= 5};
}

// s1 the squad, s0 its record: people and health have just been written
std::uint32_t squad_saved(Cpu &c) {
    const std::uint32_t squad = c.r[17].w[0], record = c.r[16].w[0], people = ld8(squad + kPeople), health = ld16(squad + kHealth);
    const bool more = g_applied.squad || people > 15 || health > 4095;
    st8(record + kSpare, static_cast<std::uint8_t>((ld8(record + kSpare) & 3) | (more ? 0xA0 | (people >> 4 & 1) << 4 | (health >> 12 & 3) << 2 : 0)));
    return 0;
}

// s1 the squad, s0 its record: people and health have just been read
std::uint32_t squad_restored(Cpu &c) {
    const std::uint32_t squad = c.r[17].w[0], spare = ld8(c.r[16].w[0] + kSpare);
    const SquadPlan plan = squad_plan(squad);
    int people = ld8(squad + kPeople), health = ld16(squad + kHealth);
    if ((spare & 0xE0) == 0xA0) {
        people |= static_cast<int>(spare & 0x10), health |= static_cast<int>(spare >> 2 & 3) << 12;
    } else if (plan.ordinary && people >= 1 && people <= 4) {
        // Saved before the spare bits were used. 17 to 20 people look like 1 to 4, but with more health than so few have.
        const int leader = ld16(squad + kLeaderHealth), full = leader + leader * 57 / 4, original = leader + leader * 3 * (plan.people - 1) / 4;
        if (health > original + 16 || std::abs(health - (full & 0xFFF)) <= 16) {
            people += 16;
            if (health + 4096 <= full + 16) health += 4096;
        }
    }
    const int most = settings().squad > 0 ? settings().squad : plan.people;  // the squad size may have been changed since
    if (plan.ordinary && people > most) people = most, health = std::min<int>(health, ld16(squad + kFullHealth));
    st8(squad + kPeople, static_cast<std::uint8_t>(people));
    st16(squad + kHealth, static_cast<std::uint16_t>(health));
    return 0;
}

// A new card: the game advises beginners to take the EASY difficulty and asks whether to set it.
// Not asked any more (the owner, 2026-12-28). NO does nothing but close the window, so the way on is the one of NO: the difficulty stays as it is, OPTIONS changes it.
// DW4_ASK_EASY=1: asked, for recordings and test scripts that answer it at a certain picture.
std::uint32_t easy_asked(Cpu &) {
    static const bool ask = [] { const char *v = std::getenv("DW4_ASK_EASY"); return v && *v == '1'; }();
    if (ask) return 0;
    std::fprintf(stderr, "[start] the question for beginners is left out\n");
    return ENTER(0x14EEF0);
}

// ---------------------------------------------------------------- the hooks
#define HOOK(address, function) {address, function}
constexpr Hook kHooks[] = {
    HOOK(0x1606F4, battle_starts),
    HOOK(0x14EE00, easy_asked),
    HOOK(0x1DF640, near_people::program_started),
    HOOK(0x1D73F8, far_people::new_turn),
    HOOK(0x1D7688, far_people::pose_wanted),
    HOOK(0x1D7928, far_people::pose_next),
    HOOK(0x1DD8E0, hidden::people_begin),
    HOOK(0x1DDA38, hidden::person_listed),
    HOOK(0x21EDE8, hidden::sun_asked),
    HOOK(0x21F588, hidden::sun_laid),
    HOOK(0x1DE9D4, far_models::model_drawn),
    HOOK(0x18C938, objects::decided_xl),
    HOOK(0x18A8F0, objects::how_solid),
    HOOK(0x16BAE8, member_made),
    HOOK(0x1CE8C4, model_wanted),
    HOOK(0x1BA174, pairs_cleared_s3),
    HOOK(0x1BA1A8, pairs_cleared_s3),
    HOOK(0x1BA230, pairs_cleared_s3),
    HOOK(0x1BA4FC, pairs_cleared_s3),
    HOOK(0x1CF324, pairs_cleared_s2),
    HOOK(0x1E0178, player_input),
    HOOK(0x1D0080, whistle::horse_moves),
    HOOK(0x19AC78, fixes::sign_seen),
    HOOK(0x1DED38, fixes::how_solid),
    HOOK(0x1A1B90, fixes::defeat_told),
    HOOK(0x223208, fixes::duel_over),
    HOOK(0x1CA078, fixes::styles_joined),
    HOOK(0x1CA1B0, fixes::parry_loaded),
    HOOK(0x1DBDB8, fixes::musou_begun),
    HOOK(0x1C0930, [](Cpu &c) { swmoves::each_frame(c); return fixes::gauge_moves(c); }),
    HOOK(0x1C44A0, swmoves::buttons),
    HOOK(0x1C1A70, swmoves::stick),
    HOOK(0x1A4120, swmoves::flash),
    HOOK(0x1EE110, swmoves::still),
    HOOK(0x1E1810, [](Cpu &c) { const std::uint32_t to = swmoves::follows(c); return to ? to : clash::camera_moves(c); }),
    HOOK(0x189C30, painted::new_ground),
    HOOK(0x1C0EF0, swmoves::way),
    HOOK(0x1BACFC, [](Cpu &c) { return swmoves::reach(c, c.r[30].w[0]); }),
    HOOK(0x1BB138, [](Cpu &c) { return swmoves::reach(c, c.r[19].w[0]); }),
    HOOK(0x1D6020, [](Cpu &c) { return swmoves::reach(c, c.r[19].w[0]); }),
    HOOK(0x1BC990, [](Cpu &c) { const std::uint32_t t = swmoves::struck(c); return t ? t : swslow::struck(c); }),
    HOOK(0x12CBA0, [](Cpu &c) { dw5::scene_rows(false); return swslow::begins(c); }),
    HOOK(0x12D1F0, [](Cpu &c) { dw5::scene_rows(false); return swslow::begins(c); }),
    HOOK(0x12D2D0, [](Cpu &) { dw5::scene_rows(true); return 0u; }),  // (the pictures of a scene go this way, and only these: 0x12C500)
    HOOK(0x20BAF0, silent::scene_xl),
    HOOK(0x1C7140, [](Cpu &c) { return dw5::in_scene(c, 0x1C7140, c.r[4].w[0], c.r[5].w[0]); }),
    HOOK(0x2099C0, [](Cpu &c) { const std::uint32_t who = ld16(c.r[4].w[0] + 2); return dw5::in_scene(c, 0x2099C0, who, ld32(ld32(here().characters) + who * here().character_size + 0x19C)); }),
    HOOK(0x1C0190, swslow::goes_on),
    HOOK(0x1C54B0, swslow::sounds),
    HOOK(0x1DBEF0, swslow::steps),
    HOOK(0x1D8AA0, swslow::walks),
    HOOK(0x1D90D0, swslow::rides),
    HOOK(0x1D7E90, swslow::before_ground),
    HOOK(0x1D73E0, swslow::after_ground),
    HOOK(0x1D7650, swslow::stands),
    HOOK(0x1E2D20, swslow::flies),
    HOOK(0x1C6790, swmoves::hurt),
    HOOK(0x1C66A0, swmoves::gains),
    HOOK(0x1BD53C, fixes::bolt_thrown),
    HOOK(0x1BD560, fixes::bolt_made),
    HOOK(0x1BC36C, fixes::somebody_finished),
    HOOK(0x1E2B68, fixes::thing_hits),
    HOOK(0x1BB9F0, fixes::blow_meets),
    HOOK(0x1C0090, attack_turns),
    HOOK(0x1598F0, fog_far),
    HOOK(0x18DEC8, level_matrices),
    HOOK(0x18D660, land::row),
    HOOK(0x18D2B0, land::box_drawn),
    HOOK(0x18D1D0, land::box_seen),
    HOOK(0x24A058, land::strip_two),
    HOOK(0x24A510, land::strip_one),
    HOOK(0x139244, camera_matrices),
    HOOK(0x13924C, camera_made),
    HOOK(0x139DC0, camera::angle_wanted),
    HOOK(0x272540, camera::ending_view),
    HOOK(0x1EFF9C, camera::follows),
    HOOK(0x1F0804, camera::follows),
    HOOK(0x1F01A4, camera::follows_attack),
    HOOK(0x12C95C, fog_curve_menu),
    HOOK(0x12CAA4, fog_curve_view),
    HOOK(0x1CC9F4, troop_far_a),
    HOOK(0x1CCB5C, troop_far_b),
    HOOK(0x16A860, squads::kept),
    HOOK(0x160E54, squads::wanted),
    HOOK(0x160EFC, squads::wanted_again),
    HOOK(0x16B418, squads::placed),
    HOOK(0x16B518, squads::made),
    HOOK(0x143158, squad_people),
    HOOK(0x16AB84, squad_free_members),
    HOOK(0x168FEC, squad_saved),
    HOOK(0x168A48, squad_restored),
    HOOK(0x197930, crowd::sound_at),
    HOOK(0x1998C0, crowd::sound),
    HOOK(0x199690, crowd::sound),
    HOOK(0x199AE0, crowd::sounds_sent),
    HOOK(0x254020, crowd::noise),
    HOOK(0x1D9D90, crowd::push_all),
    HOOK(0x1D9FA0, crowd::push_one),
    HOOK(0x1DA140, crowd::push_pair),
    HOOK(0x205A40, crowd::target_kept),
    HOOK(0x2DCB20, crowd::target_new),
    HOOK(0x218FB0, crowd::player_near),
    HOOK(0x1E2870, crowd::was_hit),
    HOOK(0x1E2BE8, crowd::is_hit),
    HOOK(0x1E4DF8, crowd::none_hit),
    HOOK(0x16F6B8, crowd::contact_soldier),
    HOOK(0x16F850, crowd::contact_other),
    HOOK(0x16F3BC, crowd::contact_line),
    HOOK(0x16FFD0, crowd::morale_changes),
    HOOK(0x205EEC, crowd::circle_starts),
    HOOK(0x206050, crowd::circle_goes_on),
    HOOK(0x206100, crowd::circle_goes_on),
    HOOK(0x203C60, crowd::strike),
    HOOK(0x13DA70, officers::record_wanted),
    HOOK(0x13D950, [](Cpu &c) { const std::uint32_t to = dw5::records_read(c); swguards::records(); swlead::records(); return to; }),
    HOOK(0x1C8D14, dw5::items_read),
    HOOK(0x1C8F10, dw5::weapons_wanted),
    HOOK(0x1C8EB0, dw5::weapons_came),
    HOOK(0x1C8E30, dw5::weapons_go),
    HOOK(0x2DB2F4, swlead::like_a_character),
    HOOK(0x2DB50C, swlead::like_a_character),
    HOOK(0x1F3214, [](Cpu &c) { swlead::reach_asked(c); return swguards::reach_asked(c); }),
    HOOK(0x1E37F8, swguards::bolt_drawn),
    HOOK(0x1CF0BC, [](Cpu &c) { swguards::weapon_given(c); return dw5::weapon_given(c); }),
    HOOK(0x1DE1C0, [](Cpu &c) { const std::uint32_t to = swguards::weapon_of_whom(c); return to ? to : dw5::weapon_of_whom(c); }),
    HOOK(0x1DE410, [](Cpu &c) { const std::uint32_t to = dw5::weapon_drawn(c); far_models::weapon_drawn(c); return to; }),
    HOOK(0x1DE728, dw5::weapon_was_drawn),
    HOOK(0x145CF0, dw5::weapon_named),
    HOOK(0x130B70, dw5::weapon_picture),
    HOOK(0x224490, dw5::duel_stance),
    HOOK(0x224550, dw5::duel_stance),
    HOOK(0x20DAC0, dw5::duel_camera),
    HOOK(0x19A650, dw5::swing),
    HOOK(0x20827C, dw5::duel_camera),
    HOOK(0x2082DC, dw5::duel_camera),
    HOOK(0x20E610, dw5::scene_hands),
    HOOK(0x13B740, dw5::weapon_value),
    HOOK(0x1377A8, dw5::names_loaded),
    HOOK(0x138C60, [](Cpu &c) { guards::name_painted(c); return dw5::names_painted(c); }),
    HOOK(0x13B7A0, guards::unit_at),
    HOOK(0x24F670, guards::next),
    HOOK(0x626630, guards::edit_begins),
    HOOK(0x6260B0, guards::edit_input),
    HOOK(0x624EE0, guards::edit_places),
    HOOK(0x625640, guards::edit_drawn),
    HOOK(0x1386B0, [](Cpu &c) { guards::name_drawn(c); return dw5::name_drawn(c, 0x1386B0); }),
    HOOK(0x138830, [](Cpu &c) { guards::name_drawn(c); return dw5::name_drawn(c, 0x138830); }),
    HOOK(0x1389A0, [](Cpu &c) { guards::name_drawn(c); return dw5::name_drawn(c, 0x1389A0); }),
    HOOK(0x624B20, officers::row_turns),
    HOOK(0x154E00, dw5::large_wanted),
    HOOK(0x1550D8, dw5::large_done),
    HOOK(0x1D79B0, dw5::fingers_rest),
    HOOK(0x1BD570, dw5::element),
    HOOK(0x1D7A90, dw5::common_motion),
    HOOK(0x1E26F4, dw5::thrown_read),
    HOOK(0x1BA770, [](Cpu &c) { const std::uint32_t to = swslow::throws(c); return to ? to : dw5::thrown_from(c); }),
    HOOK(0x1C39E0, swslow::shoots),
    HOOK(0x1BAF70, swslow::meets),
    HOOK(0x1E39F0, dw5::thrown_drawn),
    HOOK(0x155CB0, swfx::moves),
    HOOK(0x1DCE60, [](Cpu &c) { const std::uint32_t t = swslow::steps(c); return t ? t : dw5::charge_drawn(c); }),
    HOOK(0x1A3E30, dw5::charge_flash),
    HOOK(0x25F2E0, dw5::called_out),
    HOOK(0x1D62F0, dw5::ribbon_drawn),
    HOOK(0x12CB0C, swfx::drawn),
    HOOK(0x13B7C0, officers::gained_wanted),
    HOOK(0x13B780, officers::edited_wanted),
    HOOK(0x13D240, officers::force_wanted),
    HOOK(0x145E30, officers::valid_battle),
    HOOK(0x147968, officers::valid_mode),
    HOOK(0x1F80D0, officers::valid_1f80),
    HOOK(0x2493A0, officers::valid_2493),
    HOOK(0x2CF3A8, officers::valid_2cf3),
    HOOK(0x2EB520, officers::valid_2eb5),
    HOOK(0x2D9340, officers::xtreme_new),
    HOOK(0x2D9498, officers::xtreme_table),
    HOOK(0x2D9740, officers::xtreme_table),
    HOOK(0x2D9FF0, officers::xtreme_of),
    HOOK(0x2D9D30, officers::xtreme_player),
    HOOK(0x2EC210, officers::xtreme_start),
    HOOK(0x2EC1E0, officers::xtreme_start),
    HOOK(0x636BE8, officers::valid_portrait),
    HOOK(0x130930, officers::painting_wanted),
    HOOK(0x635100, officers::versus_painting),
    HOOK(0x224880, officers::versus_name),
    HOOK(0x21C594, officers::story_shown),
    HOOK(0x21C5A0, officers::story_named),
    HOOK(0x2DD958, officers::xtreme_ranked),
    HOOK(0x138B20, [](Cpu &c) { guards::name_drawn(c); return officers::name_written(c); }),
    HOOK(0x620050, officers::names_written),
    HOOK(0x62CA34, officers::names_written),
    HOOK(0x2212E0, officers::rank_entered),
    HOOK(0x2213B0, officers::rank_asked),
    HOOK(0x632D04, officers::rankings_sheet),
    HOOK(0x62CFF0, officers::rankings_sheet),
    HOOK(0x62CAF4, officers::challenge_results),
    HOOK(0x130A38, officers::painting_loaded),
    HOOK(0x637470, officers::valid_results),
    HOOK(0x146000, officers::player_set),
    HOOK(0x1410E0, officers::place_wanted),
    HOOK(0x1412CC, officers::place_aside),
    HOOK(0x14647C, officers::players_back),
    HOOK(0x1F63C4, officers::continue_first),
    HOOK(0x1F63E8, officers::continue_second),
    HOOK(0x1F6830, officers::continue_shows),
    HOOK(0x1F6A80, officers::continue_shows),
    HOOK(0x171B80, officers::voice_head),
    HOOK(0x1719A0, officers::voice_sound),
    HOOK(0x1CBC80, officers::moves_wanted),
    HOOK(0x13E490, [](Cpu &c) { command::begins(); return force::rows_ready(c); }),
    HOOK(0x140240, force::last_row),
    HOOK(0x2055C0, force::leader_goes),
    HOOK(0x15A1A0, force::right_up_to_it),
    HOOK(0x23D198, force::overview_name),
    HOOK(0x623D30, force::guards_page),
    HOOK(0x16F4B4, force::archers_walk),
    HOOK(0x1671C0, dw2::ways_in), HOOK(0x165550, dw2::gates_are), HOOK(0x168020, dw2::gates_loaded), HOOK(0x1680D0, [](Cpu &c) { command::saved(c); return dw2::gates_saved(c); }),
    HOOK(0x15FB90, [](Cpu &c) { if (const std::uint32_t sent = command::may_enter(c)) return sent; const std::uint32_t to = dw2::may_enter(c); return to ? to : force::may_enter(c); }),
    HOOK(0x162100, dw2::walks_to),
    HOOK(0x1609F0, dw2::comes_back),
    HOOK(0x246A58, dw2::chooses_from),
    HOOK(0x246C4C, dw2::chosen_within),
    HOOK(0x246E84, dw2::player_within),
    HOOK(0x246FC4, dw2::second_within),
    HOOK(0x2471DC, dw2::goes_within),
    HOOK(0x247230, dw2::may_be_target),
    HOOK(0x147FA0, force::middle_saved),
    HOOK(0x14D650, force::briefing_over),
    HOOK(0x1ADF30, [](Cpu &c) { command::drawn(c); return xtreme::page(c); }),
    HOOK(0x224E30, command::page),
    HOOK(0x1608D0, [](Cpu &c) { command::every_picture(c); return 0u; }),
    HOOK(0x185240, [](Cpu &c) { command::stage_orders(c); return 0u; }),
    HOOK(0x12E830, clash::list_closes),
    HOOK(0x1D9A30, gates::steps),
    HOOK(0x1AF560, camera::scene_lines),
    HOOK(0x21DF90, pause::asked),
    HOOK(0x21D750, pause::page),
    HOOK(0x14BEF0, xtreme::left),
    HOOK(0x13D090, unlock::is_there),
    HOOK(0x13D3A0, unlock::is_open),
    HOOK(0x13D060, unlock::opens),
    HOOK(0x13D370, unlock::opens_force),
    HOOK(0x61AEA0, unlock::legend_opens),
    HOOK(0x61B18C, unlock::legend_chosen),
    HOOK(0x147710, force::set_up),
    HOOK(0x160938, [](Cpu &c) { dw2::think_again(c); dw2::fell(c); return force::orders(c); }),
    HOOK(0x24ECC0, force::page),
    HOOK(0x19AB00, force::bar_asked),
    HOOK(0x19AC40, bars::point),
    HOOK(0x19AEA0, bars::bar),
    HOOK(0x19B080, bars::name),
    HOOK(0x1A2820, force::guard_speaks),
    HOOK(0x16E270, force::between_thoughts),
    HOOK(0x16E960, force::full_thought),
    HOOK(0x2DAB10, force::abilities),
    HOOK(0x1A2AF0, force::news),
    HOOK(0x19B050, force::bar_coloured),
    HOOK(0x13CEC0, loot::kind_asked),
    HOOK(0x13D5B0, loot::level_wanted),
    HOOK(0x13D530, loot::name_wanted),
    HOOK(0x1C97E0, loot::bonuses),
    HOOK(0x1BFAB0, loot::defeated),
    HOOK(0x1BF610, loot::learns),
    HOOK(0x177E20, loot::tenth_asked),
    HOOK(0x1772C0, loot::eleventh_asked),
    HOOK(0x1C70C0, gear::created),
    HOOK(0x1C8110, gear::worked_out),
    HOOK(0x1BC160, gear::struck),
    HOOK(0x1614E4, gear::far_blow),
    HOOK(0x161508, gear::far_beaten),
    HOOK(0x161630, gear::far_leader),
    HOOK(0x1B85C0, loot::taken),
    HOOK(0x24ACC0, loot::page_opens),
    HOOK(0x24AD08, loot::page_input),
    HOOK(0x24AD70, loot::page_leaves),
    HOOK(0x21D420, loot::page_drawn),
    HOOK(0x23B6E0, loot::panel_drawn),
    HOOK(0x21E6C0, loot::packet_sent),
    HOOK(0x23E340, loot::values_wanted),
    HOOK(0x631A30, loot::experience_page),
    HOOK(0x632CA0, loot::found_drawn),
    HOOK(0x6275A0, stage::box_input),
    HOOK(0x14BE30, stage::number_asked),
    HOOK(0x628AD0, stage::flames_drawn),
    HOOK(0x13DED0, unique::weapon_asked),
    HOOK(0x1C89F0, unique::weapon_held),
    HOOK(0x1D7840, unique::weapon_hangs),
    HOOK(0x1D7988, unique::figure_hangs),
    HOOK(0x1D7AA8, unique::common_hangs),
    HOOK(0x1C9318, unique::plain_weapons),
    HOOK(0x1C8B00, officers::rank_of),
    HOOK(0x130140, officers::file_wanted),
    HOOK(0x17B7B0, dw2::begins),
    HOOK(0x1B1E40, dw2::thing_hit),
    HOOK(0x1883DC, bars::morale),
    HOOK(0x20B2D0, dw2::scene),
    HOOK(0x1D9AA8, dw2::lines_hold),
    HOOK(0x130800, officers::file_wanted),
    HOOK(0x19D0C0, officers::event_next),
    HOOK(0x20D250, officers::duel_line),
    HOOK(0x1FD350, officers::own_line),
    HOOK(0x182BE0, officers::own_line_said),
    HOOK(0x19A7D0, officers::cry),
    HOOK(0x13C710, officers::begins_new),
    HOOK(0x13AB30, officers::from_card),
    HOOK(0x13AA90, officers::from_last),
    HOOK(0x149DE0, edited::story_goes_on),
    HOOK(0x13B4A0, edited::middle_asked),
    HOOK(0x13B450, edited::xtreme_asked),
    HOOK(0x13ABB0, officers::to_card),
    HOOK(0x623B50, officers::select_begins),
    HOOK(0x623A18, officers::lists_made),
    HOOK(0x623C7C, officers::select_input),
    HOOK(0x623F38, officers::figure_wanted),
    HOOK(0x623F4C, officers::figure_ordered),
    HOOK(0x624018, officers::figure_waits),
    HOOK(0x624314, officers::page_input),
    HOOK(0x6246F4, officers::choice_made),
    HOOK(0x13D0C0, officers::looks_asked),
    HOOK(0x13D140, officers::looks_before),
    HOOK(0x621550, officers::panel_filled),
    HOOK(0x6201B0, officers::bar_filled),
    HOOK(0x629E70, officers::points_filled),
    HOOK(0x23E2C0, officers::page_filled),
    HOOK(0x624D8C, officers::stays_dark),
    HOOK(0x22110C, officers::figure_made),
    HOOK(0x2211A8, officers::figure_costume),
    HOOK(0x2211B0, officers::figure_parts),
    HOOK(0x2206A4, officers::figure_parts_gone),
    HOOK(0x1B068C, [](Cpu &c) { return command::help_text(c) ? 0u : officers::help_line(c); }),
    HOOK(0x61FEF0, officers::figures_drawn),
    HOOK(0x6270E0, menu::rows_made),
    HOOK(0x6273D4, menu::rows_made),
    HOOK(0x626CB4, menu::row_count_v0),
    HOOK(0x6275F0, menu::row_count_v0),
    HOOK(0x627C14, menu::row_count_v0),
    HOOK(0x626CFC, menu::row_count_a1),
    HOOK(0x627428, menu::row_search),
    HOOK(0x627654, menu::list_labels),
    HOOK(0x627678, menu::list_tenth),
    HOOK(0x626F04, menu::list_glow),
    HOOK(0x626398, menu::chosen),
    HOOK(0x627D84, menu::title),
    HOOK(0x62C378, menu::input),
    HOOK(0x62C6A8, menu::glow),
    HOOK(0x629EF4, edited::entry_chosen),
    HOOK(0x238230, editor::files_wanted),
    HOOK(0x1ABF30, figures::lines_listed),
    HOOK(0x20F3B0, figures::part_placed),
    HOOK(0x12E458, reserve::made),
    HOOK(0x5E000F4, reserve::patch_full),
    HOOK(0x1DDAA8, drawn_first),
    HOOK(0x12E5D0, reserve::wanted),
    HOOK(0x12E668, reserve::given),
    HOOK(0x12E680, reserve::wanted_anywhere),
    HOOK(0x12E6E0, reserve::given),
    HOOK(0x130184, reserve::file_queued),
    HOOK(0x130490, reserve::files_linked),
    HOOK(0x12E4B0, [](Cpu &c) { const std::uint32_t to = officers::file_freed(c); return to ? to : reserve::freed(c); }),  // (two hooks at one place: only the last one counts)
    HOOK(0x1CB0C0, looks::parts_loaded),
    HOOK(0x1CABA0, looks::parts_placed),
    HOOK(0x1C99E0, looks::parts_freed),
    HOOK(0x20F240, looks::parts_drawn),
    HOOK(0x13E230, looks::body_asked),
    HOOK(0x1C8AD0, looks::model_asked),
    HOOK(0x153160, looks::face_sent),
    HOOK(0x13D2B0, looks::face_of_character),
    HOOK(0x17E030, looks::face_speaks),
    HOOK(0x20F670, figures::parts_placed),
    HOOK(0x61F3C0, editor::file_shown),
    HOOK(0x6209FC, editor::file_input),
    HOOK(0x620B00, editor::file_chosen),
    HOOK(0x621F90, editor::file_label),
    HOOK(0x61F550, editor::file_places),
    HOOK(0x620700, editor::file_drawn),
    HOOK(0x62B820, editor::page_wanted),
    HOOK(0x61EA20, editor::page_begins),
    HOOK(0x61E540, editor::page_input),
    HOOK(0x61E250, editor::page_drawn),
    HOOK(0x623C60, editor::confirm_drawn),
    HOOK(0x2001F0, editor::officer_made),
    HOOK(0x62CFC8, menu::events_places),
    HOOK(0x628070, menu::icon),
    HOOK(0x62CA84, menu::draw),
    HOOK(0x62E000, sound_page::opens),
    HOOK(0x62E028, sound_page::opened),
    HOOK(0x62E2FC, sound_page::down),
    HOOK(0x62E424, sound_page::up),
    HOOK(0x62E178, sound_page::defaults),
    HOOK(0x62E650, sound_page::input),
    HOOK(0x62E934, sound_page::glow),
    HOOK(0x62F090, sound_page::draw),
    HOOK(0x62FC30, sound_page::test_drawn),
    HOOK(0x6301F4, sound_page::test_drawn),
    HOOK(0x62E9D8, sound_page::leaves),
    HOOK(0x12E0F0, main_menu::logos),
    HOOK(0x1F5140, main_menu::original_loaded),
    HOOK(0x1F5004, main_menu::work_area),
    HOOK(0x1F53E0, main_menu::entries_made),
    HOOK(0x1F55E0, main_menu::exit_chosen),
    HOOK(0x1F6C30, main_menu::labels_drawn),
    HOOK(0x25CA30, dw2::choose),
    HOOK(0x145D80, [](Cpu &c) { const std::uint32_t to = dw2::name_text(c); return to ? to : dw5::name_asked(c); }),
    HOOK(0x12E228, dw2::free_mode),
    HOOK(0x25C460, dw2::results),
    HOOK(0x12E2C0, dw2::mode_over),
    HOOK(0x12E2B8, main_menu::unknown_mode),
};

constexpr std::uint32_t kFirst = 0x100000, kLast = 0x700000;
std::uint16_t g_index[(kLast - kFirst) / 4];
const Hook *g_hooks = kHooks;  // the ones of the program that runs
// Hooks in code of our own, which lies outside that table (0x5E000F4). Up to 1.26 their numbers were written behind its end, two bytes somewhere in this program's memory, at another place in
// every build, and that hook never ran: with the memory of the raised limits full the game got address 0. (Found by the test of playing over a network, 2026-12-30)
std::vector<const Hook *> g_beyond;

// DW4_SPY=<address>: between which of our hooks a word of the game's memory changes, for the log
void spy(const Cpu &c, std::uint32_t pc) {
    static const std::uint32_t at = [] { const char *e = std::getenv("DW4_SPY"); return e ? static_cast<std::uint32_t>(std::strtoul(e, nullptr, 16)) : 0u; }();
    static std::uint32_t value = 0, last = 0, last_ra = 0;
    if (!at) return;
    if (const std::uint32_t now = ld32(at); now != value) {
        std::fprintf(stderr, "[spy] frame %llu %08x: %08x -> %08x between %x (from %x) and %x (from %x)\n", static_cast<unsigned long long>(frame_count()), at, value, now, last, last_ra, pc, c.r[31].w[0]);
        value = now;
    }
    last = pc, last_ra = c.r[31].w[0];
}

std::uint32_t on_probe(Cpu &c, std::uint32_t pc) {
    spy(c, pc);
    if (pc - kFirst >= kLast - kFirst) {
        static const bool as_before = std::getenv("DW4_NO_BEYOND") != nullptr;  // for tests
        for (const Hook *h : g_beyond)
            if (h->pc == pc && !as_before) return h->run(c);
        return 0;
    }
    const std::uint32_t i = g_index[(pc - kFirst) / 4];
    return i ? g_hooks[i - 1].run(c) : 0u;
}

// ---------------------------------------------------------------- which program runs
Game g_boot_game = Game::Other;
bool g_complete = false;
constexpr const char *kEmpiresProgram = "prog_SLUS_209_38";

void use_hooks(Game game) {
    g_running = game;
    g_xl = game == Game::Xl;
    g_here = game == Game::Empires ? &empires::kAddresses : &kXlAddresses;
    g_modded = false;   // every frame looks again
    if (game != Game::Other) layout::start();
    std::memset(g_index, 0, sizeof g_index);
    std::size_t count = 0;
    if (game == Game::Xl) g_hooks = kHooks, count = std::size(kHooks);
    if (game == Game::Empires) g_hooks = empires::hooks(count);
    g_beyond.clear();
    for (std::size_t i = 0; i < count; ++i)
        if (const std::uint32_t at = g_hooks[i].pc - kFirst; at < kLast - kFirst) {
            if (g_index[at / 4]) std::fprintf(stderr, "[hooks] two at %X, the first one never runs\n", g_hooks[i].pc);
            g_index[at / 4] = static_cast<std::uint16_t>(i + 1);
        }
        else g_beyond.push_back(&g_hooks[i]);
}

void on_program(const std::string &name) {
    use_hooks(name.empty() ? g_boot_game : name == kEmpiresProgram ? Game::Empires : Game::Other);
    g_applied = {};
    g_speed = {};
    far_people::forget(), hidden::forget(), far_models::forget(), objects::forget(), squads::forget(), whistle::forget(), fixes::forget(), painted::forget();
    if (g_running == Game::Empires) empires::starts();
    if (g_running != Game::Other) edited::starts(g_running == Game::Empires);
    playlog::program(g_running == Game::Empires ? "Empires" : g_running == Game::Xl ? "Xtreme Legends" : "another");
}

// DW4_GOTO=<frame>:e|x[,...] starts Empires or Xtreme Legends at a frame, for tests
void planned_programs() {
    static const char *at = std::getenv("DW4_GOTO");
    while (at && *at) {
        char *end = nullptr;
        const std::uint64_t frame = std::strtoull(at, &end, 10);
        if (*end != ':') return void(at = nullptr);
        if (frame > frame_count()) return;
        if (frame == frame_count()) end[1] == 'e' ? start_empires() : start_xl();
        at = end[2] == ',' ? end + 3 : nullptr;
    }
}

bool on(const char *name) {
    const char *v = std::getenv(name);
    return v && *v && std::strcmp(v, "0") != 0;
}


}  // namespace

Settings &chosen() {
    static Settings s;
    return s;
}
// The land and the fog end at one distance, which the game sets for every place (Hu Lao Gate: 3,000 in the snow, 5,000 and 8,000 elsewhere). In the original people end there too; only squads are made within a
// fixed one, 3,000. Drawn farther than the fog reaches, people were nothing but shapes in its colour. The squads there are made all the same and come out of the fog.
int people_view() {
    static const std::uint64_t from = std::getenv("DW4_FOG_CAP") ? std::strtoull(std::getenv("DW4_FOG_CAP"), nullptr, 10) : 0;  // tests: only from this frame on, before it as up to 1.9
    const Settings &s = settings();
    return frame_count() < from ? s.troop_view : std::min(s.troop_view, s.level_view);
}

const Settings &settings() {
    static constexpr Settings kOriginal = [] {
        Settings o;
        o.unique = false;
        o.whistle = 0;
        o.fixes = false;
        o.samurai = o.skip_silent = false;
        o.clash_bar = o.clash_camera = o.clash_wave = false;
        o.scene_bars = o.gate_walls = true;
        return o;
    }();
    const Settings &s = chosen();
    return s.original ? kOriginal : s;
}

void settings_from_environment() {
    const auto number = [](const char *name, int &value) { if (const char *v = std::getenv(name)) value = std::atoi(v); };
    Settings &s = chosen();
    number("DW4_HEIGHT", s.height), number("DW4_LEVEL_VIEW", s.level_view), number("DW4_TROOP_VIEW", s.troop_view), number("DW4_DETAIL", s.detail), number("DW4_ANIMATION", s.animation), number("DW4_SCENERY", s.objects), number("DW4_TROOPS", s.troops), number("DW4_SQUAD", s.squad), number("DW4_POWER", s.power), number("DW4_SOUNDS", s.sounds), number("DW4_SOUND_DISTANCE", s.reach), number("DW4_FOV", s.fov);
    if (on("DW4_CROWDED")) s.crowded = true;
    if (on("DW4_ORIGINAL")) s.original = true, hold_widescreen(true);  // to compare with: nothing of ours, whatever the settings say. A row of the menus up to 1.13
}

Game running() { return g_running; }
bool complete_edition() { return g_complete; }
bool has_empires() { return g_complete && disc::has_disc(2) && has_built_program(kEmpiresProgram); }
void start_empires() { request_program("cdrom0:\\SLUS_209.38;1", 2, true); }
void start_xl() { request_program("", 0, true); }

void install(const std::string &program) {
    g_options.on_input = every_frame;
    g_options.on_loaded = [] { check_sizes(), bring_kinds(), far_people::forget(), hidden::forget(), far_models::forget(), objects::forget(), playlog::forget(), fixes::loaded(), painted::loaded(), squads::forget(), edited::forget(), whistle::forget(); };
    g_options.on_report = playlog::marked;
    g_options.on_program = on_program;
    playlog::start("");
    g_probe_hook = on_probe;  // also without the game: a probe must stay silent
    if (const char *v = std::getenv("DW4_SETTINGS")) open_settings(v);
    settings_from_environment();
    g_complete = program.find("core.elf") != std::string::npos;
    if (program.find("SLUS_209.38") != std::string::npos) g_boot_game = Game::Empires;
    if (g_complete || program.find("SLUS_208.12") != std::string::npos) g_boot_game = Game::Xl;
    if (g_complete) ee::live::changes_of(kEmpiresProgram, "../dw4emp");  // code translated while playing has our hooks too
    if (!g_complete && on("DW4_PLAIN")) g_boot_game = Game::Other;  // a disc's own program without any of our code, for tests to compare with
    use_hooks(g_boot_game);
    if (g_boot_game == Game::Other) return;
    g_pilot.on = on("DW4_PILOT");
    g_pilot.strong = on("DW4_PILOT_STRONG");
    g_pilot.weak = on("DW4_PILOT_WEAK");
    g_pilot.yes = on("DW4_PILOT_YES");
    if (const char *v = std::getenv("DW4_PILOT_MENUS")) g_pilot.menus = *v != '0';
    if (const char *v = std::getenv("DW4_PILOT_FROM")) g_pilot.menus_from = std::strtoull(v, nullptr, 10);
    if (const char *v = std::getenv("DW4_PILOT_HUNT")) g_pilot.hunt_after = std::strtoull(v, nullptr, 10);
    if (const char *v = std::getenv("DW4_PILOT_BATTLES")) g_pilot.stop_after = static_cast<std::uint32_t>(std::strtoul(v, nullptr, 10));
    if (g_pilot.on) std::fprintf(stderr, "[pilot] on%s\n", g_pilot.strong ? ", strong" : "");
}

std::uint32_t members() { return g_running == Game::Empires ? empires::first_member() : !roomy() ? 0x49F980u : kMemberBase + ld32(kSizes + offsetof(Sizes, members_at)); }
std::uint32_t people() { return g_running == Game::Empires ? empires::most_people() : !roomy() ? 128u : ld32(kSizes + offsetof(Sizes, people)); }
std::uint32_t character_of(std::uint32_t member) {
    const std::uint32_t first = members();
    return member < first || member >= first + people() * here().member_size ? kNobody : std::min(ld8_wide(member + 9), kNumbers - 1);
}

// kSettingsRoom: for one side with two players, with one, for both sides with two, with one (apply_settings)
std::uint32_t people_room(bool two, bool both) {
    constexpr std::uint32_t kSettingsRoom = 0x7C0C;
    return g_running == Game::Empires ? empires::people_room(two, both) : ld32(kSettingsRoom + (both ? 8 : 0) + (two ? 0 : 4));
}

std::string speed_text() {
    std::string text;
    if (g_speed.moves >= 5 && g_speed.refreshes) text = ", game speed " + std::to_string(std::min<std::uint64_t>(100, (g_speed.moves * 100 + g_speed.refreshes / 2) / g_speed.refreshes)) + " %";
    g_speed.moves = g_speed.refreshes = 0;
    return text;
}

// DW4_POKE=<address>:<value>[,...] (hexadecimal, words) holds words of the memory at a value, to measure and to try things.
void hold_words() {
    static const char *spec = std::getenv("DW4_POKE");
    if (spec && *spec == 'x' && g_running != Game::Xl) return;  // x in front: only while Xtreme Legends runs
    for (const char *p = spec && *spec == 'x' ? spec + 1 : spec; p && *p;) {
        char *end = nullptr;
        const auto at = static_cast<std::uint32_t>(std::strtoul(p, &end, 16));
        if (end == p || *end != ':') break;
        st32(at, static_cast<std::uint32_t>(std::strtoul(end + 1, &end, 16)));
        p = *end == ',' ? end + 1 : nullptr;
    }
}

// DW4_BONUS=<frame>:<kind>[:<time>][,...]: at that frame the player gets what the timed items give (0 to 2: 30 seconds of twice the attack, ...), to see its display
void give_bonus() {
    static const char *spec = std::getenv("DW4_BONUS");
    for (const char *p = spec; p; p = std::strchr(p, ',')) {
        if (*p == ',') ++p;
        unsigned long long at = 0;
        unsigned kind = 0, time = 1800;
        if (std::sscanf(p, "%llu:%u:%u", &at, &kind, &time) < 2 || frame_count() != at) continue;
        const std::uint32_t man = character(0);
        st16(man + 0x1B0 + 4 * kind, static_cast<std::uint16_t>(time)), st16(man + 0x1B2 + 4 * kind, static_cast<std::uint16_t>(time));
        st32(man + 0x1A0, ld32(man + 0x1A0) | 1u << (kind + 3));
    }
}

// DW4_NEXT=<frame>:<near>[:<element of the weapon>[:<its step>[:<gauge: 1 full, 2 full and little life, 3 empty at first, 4 and less than half of his life>]]]: at that frame the player is put before
// the nearest enemy on foot, looking at him. To try what a blow does: DW4_HITS=1 tells whom it met
void next_to_enemy() {
    static const char *spec = std::getenv("DW4_NEXT");
    static float x = 0, y = 0, z = 0;
    static std::uint32_t best = 0;
    static const bool officer = std::getenv("DW4_NEXT_OFFICER") != nullptr;
    constexpr unsigned kBefore = 240;  // so long before, he is put near their nearest squad, so that there are people of it
    unsigned long long at = 0;
    float near = 0;
    int element = -1, step = 3, gauge = 0;
    if (!spec || std::sscanf(spec, "%llu:%f:%d:%d:%d", &at, &near, &element, &step, &gauge) < 2 || frame_count() + kBefore < at || !ld32(here().characters)) return;
    const std::uint32_t man = character(0), most = ld16(man + 0x1E2), ours = ld32(ld32(here().players)), side = ours ? ld8(ours + 0x4E) : 4;
    const auto put = [&] {  // the game has its own word on where he is in the same picture: three times
        place(man, x, y, z);
        for (const std::uint32_t o : {0x7Cu, 0x84u}) stf(man + o, 3.14159265f);
    };
    const std::uint64_t since = frame_count() + kBefore - at;
    if (since == 0) {
        float least = 1e9f;
        for (std::uint32_t i = 0; i < kSquadCount; ++i) {
            const std::uint32_t s = here().squads + i * kSquadSize;
            const float far = std::hypot(ldf(s + 0x10) - ldf(man), ldf(s + 0x14) - ldf(man + 8));
            if (!ld8(s + 0x50) || !ld32(s) || ld8(s + 0x4E) == side || ld8(s + 0x4E) > 3 || far >= least) continue;
            least = far, x = ldf(s + 0x10), z = ldf(s + 0x14) + 600, y = ldf(man + 4);
        }
        // DW4_NEXT_OFFICER=1: the nearest officer with a name instead of the nearest squad
        for (std::uint32_t i = 1; officer && i < people(); ++i) {
            const std::uint32_t e = character(i), s = squad_of(i);
            const float far = std::hypot(ldf(e) - ldf(man), ldf(e + 8) - ldf(man + 8));
            if (i == 1) least = 1e9f;
            if (!s || ld8(s + 0x4E) == side || ld8(s + 0x4E) > 3 || ld32(e + 0x19C) >= 300 || static_cast<std::int16_t>(ld16(e + 0x1DE)) <= 0 || far >= least) continue;
            least = far, x = ldf(e), y = ldf(e + 4), z = ldf(e + 8) + 600;
        }
        std::fprintf(stderr, "[next] a squad %.0f away\n", static_cast<double>(least));
    }
    // DW4_NEXT_BRING=<k>: not he goes to them, their officer comes to him: the squad that many rows behind their commander's is set down beside him (0 the commander himself)
    static const char *bring = std::getenv("DW4_NEXT_BRING");
    if (bring && since < 4) {
        const std::uint32_t squad = here().squads + ((side == 0 ? kFirstSquadOfSide1 : 0u) + static_cast<std::uint32_t>(std::strtoul(bring, nullptr, 10))) * kSquadSize;
        if (since == 0) std::fprintf(stderr, "[next] brings squad %u of side %u, %u people, from %.0f %.0f\n", (squad - here().squads) / kSquadSize, ld8(squad + 0x4E), ld8(squad + 0x50), static_cast<double>(ldf(squad + 0x10)), static_cast<double>(ldf(squad + 0x14)));
        if (ld32(squad) && ld8(squad + 0x50)) stf(squad + 0x10, ldf(man) + 300), stf(squad + 0x14, ldf(man + 8) + 300);
        for (std::uint32_t i = 1; i < people(); ++i)
            if (squad_of(i) == squad) place(character(i), ldf(man) + 200 + static_cast<float>(i % 5) * 60, ldf(man + 4), ldf(man + 8) + 200 + static_cast<float>(i % 3) * 60);
    } else if (since < 4) {
        put();
    }
    if (frame_count() < at) return;
    if (element >= 0) st8(man + 0x210, static_cast<std::uint8_t>(element)), st8(man + 0x211, static_cast<std::uint8_t>(step));
    // nobody dies, to see a row of blows to its end; DW4_NEXT_DIE=1: they do; =<life>: they have so much in every picture, so only a blow that takes more finishes them
    static const int mortal = std::getenv("DW4_NEXT_DIE") ? std::atoi(std::getenv("DW4_NEXT_DIE")) : 0;
    static const std::uint64_t weak = std::getenv("DW4_NEXT_WEAK") ? std::strtoull(std::getenv("DW4_NEXT_WEAK"), nullptr, 10) : ~0ull;  // from so many pictures on everybody of theirs has 5 of life left
    for (std::uint32_t i = 1; mortal != 1 && i < people(); ++i)
        if (const std::uint32_t e = character(i); squad_of(i) && static_cast<std::int16_t>(ld16(e + 0x1DE)) > 0) st16(e + 0x1DE, static_cast<std::uint16_t>((frame_count() - at >= weak ? 5 : mortal ? mortal : ld16(e + 0x1DC)) * 16));
    st16(man + 0x19A, static_cast<std::uint16_t>(ld16(man + 0x19A) / 11 * 11 + 9));  // a strong weapon: six blows in a row
    if (gauge == 1 || gauge == 2) st16(man + 0x1E4, static_cast<std::uint16_t>(most * 16));
    if (gauge >= 3 && frame_count() == at) st16(man + 0x1E4, 0);
    if (gauge != 4 || frame_count() == at) st16(man + 0x1DE, static_cast<std::uint16_t>(ld16(man + 0x1DC) * (gauge == 2 ? 2 : gauge == 4 ? 7 : 16)));  // 4: empty and less than half of his life, once
    if (frame_count() == at) {
        float least = 1e9f;
        for (std::uint32_t i = 1; i < people(); ++i) {
            const std::uint32_t e = character(i), squad = squad_of(i);
            const float far = std::hypot(ldf(e) - ldf(man), ldf(e + 8) - ldf(man + 8));
            if (!squad || ld8(squad + 0x4E) == side || static_cast<std::int16_t>(ld16(e + 0x1DE)) <= 0 || is_down(e) || ld8_wide(e + 0x1AF) != kNobody || far >= least || (officer && ld32(e + 0x19C) >= 300)) continue;
            least = far, best = i;
        }
        if (best) x = ldf(character(best)), y = ldf(character(best) + 4), z = ldf(character(best) + 8) + near;
        else x = 0;
        std::fprintf(stderr, "[next] before %u, who was %.0f away; he has style %u, life %u, gauge %u of %u\n", best, static_cast<double>(least), ld8(man + 0x191), ld16(man + 0x1DE) / 16, ld16(man + 0x1E4) / 16, most);
    }
    if (frame_count() < at + 3 && x != 0) put();
    static const bool where = std::getenv("DW4_NEXT_LOG") != nullptr;  // in every picture, where that enemy is, as seen from him
    if (where && best) {
        const std::uint32_t e = character(best);
        const float dx = ldf(e) - ldf(man), dz = ldf(e + 8) - ldf(man + 8), way = ldf(man + 0x84);
        std::fprintf(stderr, "[where] %llu: move %u at %.0f; he is %.0f ahead, %.0f aside, %.0f up, his move %u at %.0f, life %d\n", static_cast<unsigned long long>(frame_count() - at), ld16(man + 0x40), static_cast<double>(ldf(man + 0x44)),
                     static_cast<double>(dx * std::sin(way) + dz * std::cos(way)), static_cast<double>(dx * std::cos(way) - dz * std::sin(way)), static_cast<double>(ldf(e + 4) - ldf(man + 4)), ld16(e + 0x40), static_cast<double>(ldf(e + 0x44)),
                     static_cast<std::int16_t>(ld16(e + 0x1DE)) / 16);
    }
    static const bool alone = std::getenv("DW4_NEXT_ALONE") != nullptr;  // the two of them, everybody else is far away
    for (std::uint32_t i = 1; alone && best && i < people(); ++i)
        if (i != best && squad_of(i)) place(character(i), ldf(man) + 9000, ldf(man + 4), ldf(man + 8) + static_cast<float>(i) * 100);
    static const bool guards = std::getenv("DW4_NEXT_GUARD") != nullptr;  // that enemy looks at him and guards, whatever he does: the mark of a guard in the row of his move
    if (guards && best && ld32(character(best) + 0x5C) && ld16(character(best) + 0x40) < 17) {
        st32(ld32(character(best) + 0x5C), ld32(ld32(character(best) + 0x5C)) | 0x10);
        for (const std::uint32_t o : {0x7Cu, 0x84u}) stf(character(best) + o, ldf(man + 0x84) > 0 ? ldf(man + 0x84) - 3.14159265f : ldf(man + 0x84) + 3.14159265f);
    }
    static const bool strong = std::getenv("DW4_NEXT_STRONG") != nullptr;  // everybody else has a strong weapon too
    for (std::uint32_t i = 1; strong && i < people(); ++i)
        if (const std::uint32_t e = character(i); ld8(e + 0x191) < 55) st16(e + 0x19A, static_cast<std::uint16_t>(ld16(e + 0x19A) / 11 * 11 + 9));
    static const std::uint64_t parry = std::getenv("DW4_NEXT_PARRY") ? std::strtoull(std::getenv("DW4_NEXT_PARRY"), nullptr, 10) : 0;  // so many pictures after that he begins to parry, as the game lets him do it
    if (parry && best && frame_count() == at + parry) {
        const std::uint32_t e = character(best), row = ld32(e + 0x64) + 0x6C0;  // what 0x1C4F90 writes for move 108
        st16(e + 0x40, 0x6C), st16(e + 0x42, 0x1FF), st32(e + 0x5C, row), st32(e + 0x58, ld32(row + 4)), st32(e + 0x60, ld32(e + 0x68)), stf(e + 0x44, 0.0f);
        stf(e + 0x48, static_cast<float>(ld32(ld32(row + 4) + 4))), stf(e + 0x4C, 1.0f), stf(e + 0x50, 1.0f);
        std::fprintf(stderr, "[next] %u, style %u, begins to parry: motion %X, %u long\n", best, ld8(e + 0x191), ld32(row + 4), ld32(ld32(row + 4) + 4));
    }
    static bool begun = false;  // he stands right before him until the first blow
    if (const std::uint32_t now = ld16(man + 0x40); alone && best && !begun) {
        const std::uint32_t his = ld16(character(best) + 0x40);
        if (now >= 150 && now != 169 && (his == 103 || his == 104 || (his > 16 && his < 51))) begun = true;
        else
            for (const std::uint32_t o : {0x00u, 0x10u, 0x90u}) {  // only aside: with another height he would fall
                stf(character(best) + o, ldf(man) + near * std::sin(ldf(man + 0x84)));
                stf(character(best) + o + 8, ldf(man + 8) + near * std::cos(ldf(man + 0x84)));
            }
    }
    static const std::uint32_t around = std::getenv("DW4_NEXT_AROUND") ? static_cast<std::uint32_t>(std::atoi(std::getenv("DW4_NEXT_AROUND"))) : 0;  // while he makes this move: everybody of theirs within 450
    if (around && ld16(man + 0x40) == around)
        for (std::uint32_t i = 1; i < people(); ++i) {
            const std::uint32_t e = character(i), squad = squad_of(i);
            const float dx = ldf(e) - ldf(man), dz = ldf(e + 8) - ldf(man + 8), way = ldf(man + 0x84);
            if (!squad || ld8(squad + 0x4E) == side || std::hypot(dx, dz) > 450) continue;
            std::fprintf(stderr, "[around] %llu %.0f %u %.0f %.0f %.0f %u %.0f\n", static_cast<unsigned long long>(frame_count() - at), static_cast<double>(ldf(man + 0x44)), i, static_cast<double>(dx * std::sin(way) + dz * std::cos(way)),
                         static_cast<double>(dx * std::cos(way) - dz * std::sin(way)), static_cast<double>(ldf(e + 4) - ldf(man + 4)), ld16(e + 0x40), static_cast<double>(ldf(e + 0x44)));
        }
    static int life = -1;
    if (const int now = static_cast<std::int16_t>(ld16(man + 0x1DE)) / 16; gauge == 4 && now != life) std::fprintf(stderr, "[life] %llu: %d, gauge %d\n", static_cast<unsigned long long>(frame_count() - at), life = now, ld16(man + 0x1E4) / 16);
    static std::uint32_t move = ~0u;  // every move he makes from then on
    if (const std::uint32_t now = ld16(man + 0x40); now != move) {
        move = now;
        std::fprintf(stderr, "[move] %llu: %u, gauge %d, life %d, flags %08X\n", static_cast<unsigned long long>(frame_count() - at), now, ld16(man + 0x1E4) / 16, ld16(man + 0x1DE) / 16, ld32(man + 0x1A0));
    }
}

// DW4_STAND=<frame>:<x>:<y>:<z>:<direction in degrees>: at that frame the player is put there and looks that way, to see a certain place
void stand_there() {
    if (std::uint32_t at; swguards::shown(at) || force::leader_shown(at)) {  // DW4_SHOW: before one of the soldiers of Samurai Warriors
        const std::uint32_t man = character(0);
        static const float near = std::getenv("DW4_SHOW_NEAR") ? static_cast<float>(std::atof(std::getenv("DW4_SHOW_NEAR"))) : 330;
        place(man, ldf(at), ldf(at + 4), ldf(at + 8) + near);
        for (const std::uint32_t o : {0x7Cu, 0x84u}) stf(man + o, 3.14159265f);
    }
    static const char *visit = std::getenv("DW4_VISIT");
    unsigned long long when = 0;
    unsigned who = 0, how_long = 0;
    float near = 300, vx = 0, vz = 0;
    if (visit && std::sscanf(visit, "%llu:%u:%f:%u", &when, &who, &near, &how_long) >= 2 && frame_count() >= when && frame_count() <= when + (how_long ? how_long : who < 1000 ? 340 : 3000) && (frame_count() < when + 200 ? frame_count() % 40 == when % 40 : frame_count() % (who < 1000 ? 4 : 120) == when % (who < 1000 ? 4 : 120)) && looks::visit(g_cpu, who, vx, vz)) {
        const std::uint32_t man = character(0);
        place(man, vx, ldf(man + 4), vz + near);
        for (const std::uint32_t o : {0x7Cu, 0x84u}) stf(man + o, 3.14159265f);
    }
    static const char *spec = std::getenv("DW4_STAND");
    unsigned long long at = 0;
    float x, y, z, way = 0;
    for (const char *one = spec; one; one = std::strchr(one, '+')) {  // several with a + between them
        if (*one == '+') ++one;
        if (std::sscanf(one, "%llu:%f:%f:%f:%f", &at, &x, &y, &z, &way) < 4 || frame_count() < at || frame_count() > at + 2) continue;
        const std::uint32_t man = character(0);
        place(man, x, y, z);
        for (const std::uint32_t o : {0x7Cu, 0x84u}) stf(man + o, way * 3.14159265f / 180);
    }
}

// DW4_TRACE_TURN=<frames>: where the camera looks and where the player does, every so many frames
void trace_turn() {
    static const std::uint64_t every = [] { const char *v = std::getenv("DW4_TRACE_TURN"); return v ? std::strtoull(v, nullptr, 10) : 0ull; }();
    if (!every || frame_count() % every) return;
    const auto degrees = [](std::uint32_t at) { return std::bit_cast<float>(ld32(at)) * 57.29578f; };
    const std::uint32_t man = character(0), view = here().views;
    const float camera = degrees(view + 0x24), faces = degrees(man + 0x7C);
    std::fprintf(stderr, "[look] frame %llu: camera %.0f, player %.0f (%.0f %.0f %.0f), apart %.0f, pitch %.0f, at %.0f %.0f, stands %.2f %.2f, moves %u, motion %u, %.1f of %.1f, pace %.3f %.3f\n", static_cast<unsigned long long>(frame_count()), camera, faces, degrees(man + 0x74), degrees(man + 0x84), degrees(man + 0x64),
                 std::remainder(faces - camera, 360.0f), degrees(view + 0x20), std::bit_cast<float>(ld32(man + 0x30)), std::bit_cast<float>(ld32(man + 0x38)), ldf(man), ldf(man + 8), ld8(man + 0x191), ld16(man + 0x40), ldf(man + 0x44), ldf(man + 0x48), ldf(man + 0x4C), ldf(man + 0x50));
    for (std::uint32_t v = 1; v < 3; ++v) {  // the halves of two players: whom they look at
        const float x = std::bit_cast<float>(ld32(view + v * 0x100 + 0x70)), z = std::bit_cast<float>(ld32(view + v * 0x100 + 0x78));
        std::fprintf(stderr, "[look] view %u: %.0f from the first character, %.0f from the second\n", v, std::hypot(x - ldf(character(0)), z - ldf(character(0) + 8)), std::hypot(x - ldf(character(1)), z - ldf(character(1) + 8)));
    }
}

// DW4_COUNT=<frames>: how many people there are and how many of them are drawn, every so many frames
void count_people() {
    static const std::uint64_t every = [] { const char *v = std::getenv("DW4_COUNT"); return v ? std::strtoull(v, nullptr, 10) : 0ull; }();
    if (!every || frame_count() % every || people() <= 128) return;
    std::uint32_t there = 0, drawn = 0;
    for (std::uint32_t i = 0; i < people(); ++i) there += i != kNobody && ld8_wide(character(i) + 0x1AE) == i;
    const std::uint32_t models = g_running == Game::Empires ? 406 : ld32(kSizes + offsetof(Sizes, models)), records = drawing_records();
    for (std::uint32_t i = 0; records && i < models; ++i) drawn += ld32(records + i * kDrawingSize + 0x28) != kNobody;
    std::fprintf(stderr, "[count] frame %llu: %u people, %u drawn\n", static_cast<unsigned long long>(frame_count()), there, drawn);
    far_people::report();
    hidden::report();
    far_models::report();
}

void every_frame() {
    planned_programs();
    check_sizes();
    hold_words();
    give_bonus();
    stand_there();
    next_to_enemy();
    clock_frames();
    if (g_xl) apply_settings();
    enhanced::every_frame();
    if (g_running != Game::Other) painted::every_frame();
    icons::every_frame();
    trace_turn();
    if (g_modded) menu::every_frame();
    dw5::every_frame();
    if (g_running != Game::Other) layout::every_frame();
    if (g_running == Game::Empires) empires::every_frame();
    if (g_running != Game::Other) crowd::every_frame(), fixes::every_frame(), loot::every_frame();
    if (g_running == Game::Xl) dw2::every_frame();
    if (g_pilot.on) pilot_menus();
    count_people();
    if (g_running != Game::Other) playlog::every_frame();
}

}  // namespace dw4ce
