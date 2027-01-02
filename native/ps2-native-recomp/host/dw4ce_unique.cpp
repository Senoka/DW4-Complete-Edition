// UNIQUE OFFICERS (SETTINGS): the better known of the officers without a face of their own fight with the weapon and the moves of a character that suit them,
// Zhang Jiao's brothers with the fans of Sima Yi and Zhuge Liang, the chiefs of the Nanman with Gan Ning's sword. Who gets whose, and why, is in
// mods/unique_officers.txt.
//
// In both games an officer's record says which moves he has and which kind of weapon, and a battle loads what the records of those who fight in it ask for,
// so nothing else is needed than other numbers there. They are changed between battles only: what a running one has loaded stays right. A battle has room for
// every kind of moves there is in Xtreme Legends, and for 47 in Empires; one that would come close to that gets the plain ones.
//
// The scenes of the story were made for the weapons these officers have in the original: which weapon a person of a scene holds, and how he stands, goes by it.
// So there each has his plain one (weapon_asked), and a battle loads it as well (plain_weapons). (Until 1.10 they stood there with empty hands.)
// Not where two meet for a duel, or part after it: these scenes are the same in every battle and made for every weapon there is, and he fights with the new one.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_gear.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_loot.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace dw4ce::unique {

using namespace ps2;

namespace {

struct Row { std::uint16_t record; std::uint8_t was_moves, was_weapon, moves; };
#include "dw4ce_unique.inc"
struct Of {
    const Row *rows;
    std::uint32_t count, records, size, weapon;  // pointer to the records, how large one is, where the kind of weapon is in it (the moves are at 6)
    std::uint32_t routine, styles, most;         // what puts together the moves a battle needs, its list of them, which 0x44 ends, and how many we let it have
};
constexpr Of kGames[2] = {{kXl, std::size(kXl), 0x362678, 24, 0x15, 0x1CBC80, kinds::kMoves, kinds::kMostMoves - 2}, {kEmpires, std::size(kEmpires), 0x3C80F4, 26, 0x16, 0x1CA3A0, 0x5DFD40, 45}};
constexpr std::uint32_t kMoves = 6;
const Of &of() { return kGames[running() == Game::Empires]; }

// What a played officer has gained says which kind of weapon he has (dw4ce_officers.cpp): twice, for the Xtreme mode too
void weapon_of(std::uint32_t name, std::uint32_t from, std::uint32_t to) {
    for (const std::uint32_t table : {0x7E00100u, 0x7E16000u})
        if (const std::uint32_t at = table + name * 24; ld8(at) && ld8(at + 5) == from) st8(at + 5, static_cast<std::uint8_t>(to));
}

void apply(bool on, bool records_too) {
    const Of &g = of();
    const std::uint32_t records = ld32(g.records);
    if (!records || records >= kRamSize) return;
    for (std::uint32_t i = 0; i < g.count; ++i) {
        const Row &r = g.rows[i];
        const std::uint32_t at = records + r.record * g.size, moves = ld8(at + kMoves), weapon = ld8(at + g.weapon);
        const std::uint32_t old_moves = on ? r.was_moves : r.moves, old_weapon = on ? r.was_weapon : r.moves, new_moves = on ? r.moves : r.was_moves, new_weapon = on ? r.moves : r.was_weapon;
        if (records_too && moves == old_moves && weapon == old_weapon) st8(at + kMoves, static_cast<std::uint8_t>(new_moves)), st8(at + g.weapon, static_cast<std::uint8_t>(new_weapon));
        if (running() == Game::Xl) weapon_of(ld16(at), old_weapon, new_weapon);
    }
}

bool wanted() { return complete_edition() && settings().unique; }

// The row of who has this record, if he has the weapon of that row now. Whoever plays an officer the battle does not have gets a copy of his record behind all others
const Row *has_now(std::uint32_t record) {
    const Of &g = of();
    const std::uint32_t records = ld32(g.records), at = records + record * g.size;
    if (!records || records >= kRamSize) return nullptr;
    static Row found;  // a player with a weapon he has found (WEAPON LOOT)
    std::uint8_t moves = 0, weapon = 0, now = 0;
    if (loot::changed_record(record, moves, weapon, now)) return found = {static_cast<std::uint16_t>(record), moves, weapon, now}, ld8(at + g.weapon) == now ? &found : nullptr;
    if (!wanted()) return nullptr;
    const Row *same_name = nullptr;
    for (std::uint32_t i = 0; i < g.count; ++i) {
        const Row &r = g.rows[i];
        if (ld8(at + g.weapon) != r.moves) continue;
        if (r.record == record) return &r;
        if (!same_name && ld16(records + r.record * g.size) == ld16(at)) same_name = &r;
    }
    return same_name;
}

}  // namespace

namespace {
// The scenes of both games
struct Range { std::uint32_t from, to; };
struct Scenes {
    Range steps[3];                          // the code that asks which weapon somebody of a scene has: its steps, in Empires also what fetches the motions
                                             // and what lists the files of a scene of the story
    std::uint32_t squads, here, leader;      // (side) how many squads; (side, squad) is it there, and the record of who leads it
    std::uint32_t second_here, second;       // Empires has a second one in some
    std::uint32_t items, models, files, load;  // the weapons, the models they are made of, the file of each model, and what fetches one
};
constexpr Scenes kScenes[2] = {
    {{{0x208000, 0x20E400}}, 0x1433A0, 0x142990, 0x1431A0, 0, 0, 0x362AB8, 0x54F2A0, 0x319410, 0x130140},
    {{{0x204C00, 0x20B000}, {0x2D7D90, 0x2D7EF0}, {0x2DE680, 0x2DE980}}, 0x1407A0, 0x13FD60, 0x140580, 0x140380, 0x1404A0, 0x3C84A0, 0x5D7D60, 0x37CC90, 0x130460}};
const Scenes &scenes() { return kScenes[running() == Game::Empires]; }
bool scene_asks(std::uint32_t back) {
    for (const Range &r : scenes().steps)
        if (back >= r.from && back < r.to) return complete_edition() && (wanted() || loot::any_changed());
    return false;
}
const Row *g_asked = nullptr;  // of whom a scene has asked last

// Two meet: the scenes every battle has (XL: 0 a duel is offered, 1 and 2 how it ends; those of the stage's own story come from 3 on). The game marks them when
// they begin (XL 0x20B5B4, Empires 0x208A80)
bool two_meet() { return running() == Game::Empires ? ld32(0x5FE000) & 0x40 : ld32(0x578434) & 0x80; }
}  // namespace

// 0x13DED0 (Empires 0x13E350): which kind of weapon belongs to the record a0? In a scene it is the one he had in the original
std::uint32_t weapon_asked(Cpu &c) {
    const std::uint32_t back = c.r[31].w[0];
    loot::record_asked(c.r[4].w[0]);
    if (!scene_asks(back)) return 0;
    const Row *r = g_asked = has_now(c.r[4].w[0]);
    static const bool log = std::getenv("DW4_SCENE_LOG") != nullptr;
    if (log) std::fprintf(stderr, "[scene] %llu from %X: record %u has weapon %u, here %d\n", static_cast<unsigned long long>(frame_count()), back, c.r[4].w[0], ld8(ld32(of().records) + c.r[4].w[0] * of().size + of().weapon), r ? r->was_weapon : -1);
    if (!r) return 0;
    if (running() == Game::Empires && back >= 0x2D7D90 && back < 0x2D7EF0) {  // which motions the scenes of a battle need (a mark for each, at s2): both
        for (const std::uint32_t table : {0x3BE6D0u, 0x3BE700u}) st32(c.r[18].w[0] + ld8(table + r->was_weapon) * 4, 1);
        return 0;
    }
    if (back < 0x2DE680 && two_meet()) return 0;
    c.r[2].sd[0] = r->was_weapon;
    return back | 1u;
}

// 0x1C89F0 (0x1C65F0): which weapon does the person a0 on the field hold? A scene notes that for the players when it begins, and gives it to him whom its script
// names if that is a player's officer. Then it is the plain one of the same level
std::uint32_t weapon_held(Cpu &c) {
    constexpr std::uint32_t kLevels = 11;
    const std::uint32_t back = c.r[31].w[0];
    if (!scene_asks(back)) return 0;
    const bool empires = running() == Game::Empires;
    // the scene has not begun yet: what it will be says its number (at s2) in Xtreme Legends, a flag of the caller (s1) in Empires. From 0x20B26C it is a duel
    if (empires ? c.r[17].w[0] != 0 : back == 0x20B274 || ld8(c.r[18].w[0]) < 3) return 0;
    const std::uint32_t at = ld32(empires ? 0x3C7E48 : 0x3623C0) + c.r[4].w[0] * (empires ? 0x240 : 0x230), item = ld16(at + 0x19A);
    const Row *r = has_now(ld32(at + 0x19C));
    if (!r || item / kLevels != ld8(ld32(of().records) + ld32(at + 0x19C) * of().size + of().weapon)) return 0;
    c.r[2].sd[0] = r->was_weapon * kLevels + item % kLevels;
    return back | 1u;
}

// 0x1437E0 in Empires: the weapon of a commander (a0 the side, a1 which one) as he was equipped for the battle. A step of a scene that hands it out has asked for
// his kind right before
std::uint32_t weapon_equipped(Cpu &c) {
    constexpr std::uint32_t kLevels = 11, kEquipped = 0x4D7BAA, kSide = 420, kCommander = 42;
    const std::uint32_t back = c.r[31].w[0], item = ld16(kEquipped + c.r[4].w[0] * kSide + c.r[5].w[0] * kCommander);
    if (!scene_asks(back) || two_meet() || !g_asked || item / kLevels != g_asked->moves) return 0;
    c.r[2].sd[0] = g_asked->was_weapon * kLevels + item % kLevels;
    return back | 1u;
}

// 0x1C9318 (0x1C6F48): the weapons of everybody who leads a squad have been asked for, a file for each model that is not there yet. Now those for the scenes
std::uint32_t plain_weapons(Cpu &c) {
    constexpr std::uint32_t kItem = 16, kLevels = 11, kModel = 128, kAt = 8, kNoModel = 0xFF;
    if (running() == Game::Xl && complete_edition()) gear::models_wanted(c);
    if (!complete_edition() || !(wanted() || loot::any_changed())) return 0;
    const Scenes &s = scenes();
    const bool empires = running() == Game::Empires;
    std::uint64_t kinds_of = 0;
    const auto needs = [&](std::uint32_t record) { if (const Row *r = has_now(record); r && r->was_weapon < 50) kinds_of |= std::uint64_t{1} << r->was_weapon; };
    for (std::uint32_t player = 0; player < 2; ++player)
        if (empires ? player < ld32(0x3C811C) : ld32(0x3626CC) >> player & 1) needs(empires ? ld16(0x4D7EF6 + player * 48) : ld16(0x46E4D0 + player * 482 + 0x198));
    Guest g(c);
    const auto ask = [&](std::uint32_t function, std::uint32_t side, std::uint32_t squad) { return g.arg(0, side), g.arg(1, squad), g.call(function); };
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0, n = ask(s.squads, side, 0) & 0xFF; i < n; ++i) {
            if (!ask(s.here, side, i)) continue;
            needs(ask(s.leader, side, i));
            if (s.second && ask(s.second_here, side, i)) needs(ask(s.second, side, i));
        }
    // a scene of the story in Empires has its files in memory already, all in one
    const std::uint32_t load = empires && ld32(0x3C8130) & 0x2000000u ? 0x2DEEA0 : s.load;
    std::uint32_t more = 0;
    for (std::uint32_t item = 0; item < 64 * kLevels; ++item)
        for (std::uint32_t k = 0; k < 2 && kinds_of >> item / kLevels & 1; ++k) {
            const std::uint32_t model = ld8(ld32(s.items) + item * kItem + k), at = s.models + model * kModel + kAt;
            if (model == kNoModel || ld32(at)) continue;
            g.arg(0, ld16(s.files + model * 2));
            if (const std::uint32_t there = g.call(load)) st32(at, there), ++more;
        }
    if (more) std::fprintf(stderr, "[unique] %u more models of plain weapons, for scenes\n", more);
    return 0;
}

void now() {
    if (!complete_edition()) return;
    apply(wanted(), true);
    looks::as_they_were();
}
void gained() {
    if (complete_edition()) apply(wanted(), false);
}

std::uint32_t battle(Cpu &c) {
    static bool asks = false;
    if (asks || !complete_edition()) return 0;
    now();
    loot::battle(c);
    if (running() == Game::Xl) force::leaders_armed();
    if (!wanted()) {
        looks::battle(c, false);
        return 0;
    }
    static const bool many = std::getenv("DW4_MANY_KINDS") != nullptr;  // for tests: everybody without a face of his own has the moves of another character
    for (std::uint32_t i = 0, n = ld32(of().records + 4); many && running() == Game::Xl && i < n; ++i)
        if (const std::uint32_t at = ld32(of().records) + i * of().size; ld8(at + kMoves) >= 44) st8(at + kMoves, static_cast<std::uint8_t>(i % 42)), st8(at + of().weapon, static_cast<std::uint8_t>(i % 42));
    static const char *test = std::getenv("DW4_MOVES");  // DW4_MOVES=<moves>: the first player has these moves and their weapon, for tests
    if (test && *test)
        if (const std::uint32_t at = ld32(of().records) + (running() == Game::Empires ? 543 : ld16(0x46E4D0 + 0x198)) * of().size, n = static_cast<std::uint32_t>(std::strtoul(test, nullptr, 10)); n < 44)
            st8(at + kMoves, static_cast<std::uint8_t>(n)), st8(at + of().weapon, static_cast<std::uint8_t>(n));
    asks = true;
    Guest(c).call(of().routine);
    asks = false;
    std::uint32_t n = 0;
    while (n <= of().most && ld8(of().styles + n) != 0x44) ++n;
    if (n > of().most) apply(false, true);
    std::fprintf(stderr, "[unique] this battle needs %u kinds of moves%s\n", n, n > of().most ? ": too many, everybody has the plain ones" : "");
    looks::battle(c, true);  // last: asking the game has made the figures of the players' own officers anew
    return 0;
}

// ---------------------------------------------------------------- in which hand a weapon is (Xtreme Legends)
//
// Bone 33 of a body is what the left hand holds and hangs on it, bone 32 what the right hand holds. With Cao Ren (39) and Zhou Tai (40) bone 32 hangs on bone 33
// instead, on the shield and on the sheath, and their moves say where the blade is from there (16.6 and 29.4 at least; those of the other 42 kinds of weapon begin at
// the hand: runs/handmoves.py, runs/handbones.py). In the original everybody has his own weapon, so it lies in the body and nobody asks. With another weapon in his
// hands Cao Ren held it in the left one, and the blade of his shield flew beside whoever had that. So the weapon says it: the one that is drawn, which in a scene of
// the story is the original one again.
namespace {
constexpr std::uint32_t kRight = 32, kLeft = 33, kBone = 0x90, kParent = 0x88, kShield = 39, kSheath = 40, kOfKind = 11, kKindsHeld = 44;

// The kind of the weapon the record of somebody drawn shows; -1: none of the 44, or nothing at all
int kind_shown(std::uint32_t record) {
    const std::uint32_t drawn = ld32(record + 0x34), table = ld32(scenes().items);
    if (!drawn || drawn >= kRamSize || !table || table >= kRamSize) return -1;
    // Which models: by what is drawn. (The two numbers behind, at 0x3878, are left from whoever had the record before: an officer in the scene before a duel.)
    const auto model = [&](std::uint32_t at) { return at >= scenes().models && at < scenes().models + 0xFF * 0x80 ? (at - scenes().models) / 0x80 : 0xFFu; };
    const std::uint32_t second = model(ld32(drawn + 0x3868)), first = model(ld32(drawn + 0x386C));
    if (dw5::ours(ld32(drawn + 0x3868)) || dw5::ours(ld32(drawn + 0x386C))) return static_cast<int>(dw5::kFirstKind);  // of one of the 19: each hangs on its hand
    if (first == 0xFF && second == 0xFF) return -1;
    static int last = 0;  // mostly somebody asks for the same again
    const auto is = [&](std::uint32_t kind) {
        for (std::uint32_t at = table + kind * kOfKind * 16, i = 0; i < kOfKind; ++i, at += 16)
            if (ld8(at) == first && ld8(at + 1) == second) return true;
        return false;
    };
    if (is(static_cast<std::uint32_t>(last))) return last;
    for (std::uint32_t k = 0; k < kKindsHeld; ++k)
        if (is(k)) return last = static_cast<int>(k);
    return -1;
}
// Created officers could have the moves of these two in the original as well, and held it wrong: so it is one of the BATTLE FIXES too
bool weapons_change() { return complete_edition() && running() == Game::Xl && (settings().loot || settings().unique || settings().fixes); }
}  // namespace

// The motion of a person has been put on the bones of the record he is drawn with, and where they are in the world comes next
static void hang(std::uint32_t record, std::uint32_t man) {
    const std::uint32_t bones = ld32(record + 0x10), left = ld32(bones + kLeft * kBone + kParent);
    if (ld16(record + 0x1E) <= kLeft || left < bones + kBone || left >= kRamSize) return;
    const int kind = kind_shown(record);
    if (kind < 0) return;
    const std::uint32_t is = bones + kRight * kBone + kParent, to = kind == kShield || kind == kSheath ? bones + kLeft * kBone : left - kBone;  // (the right hand is the bone before the left one)
    if (ld32(is) == to) return;
    st32(is, to);
    static int told = 0;
    if (told++ < 12) std::fprintf(stderr, "[hand] %llu: body %u, weapon of %d: the right weapon hangs on the %s\n", static_cast<unsigned long long>(frame_count()), ld8(man + 0x192), kind, to == left - kBone ? "right hand" : "left weapon");
}
// 0x1D7840: of everybody in a battle or a scene (s2 the record, s0 the person)
std::uint32_t weapon_hangs(Cpu &c) {
    if (weapons_change()) hang(c.r[18].w[0], c.r[16].w[0]);
    return 0;
}
// 0x1D7988: of the figure in the menus (s0 the record; whose it is stands at +0x28)
std::uint32_t figure_hangs(Cpu &c) {
    if (weapons_change()) hang(c.r[16].w[0], ld32(0x3623C0) + (ld32(c.r[16].w[0] + 0x28) & 0x3FF) * 0x230);
    return 0;
}

// 0x1D7AA8: a motion everybody has (hit, riding ...) is put right for four weapons: 29, 35, 39 and 40. The game asks for the body (v0)
std::uint32_t common_hangs(Cpu &c) {
    const std::uint32_t body = c.r[2].w[0];
    const auto special = [](std::uint32_t k) { return k == 0x1D || k == 0x23 || k == kShield || k == kSheath; };
    if (!weapons_change()) return 0;
    const int kind = kind_shown(c.r[16].w[0]);
    if (kind < 0 || static_cast<std::uint32_t>(kind) == body || (!special(static_cast<std::uint32_t>(kind)) && !special(body))) return 0;
    c.r[2].sd[0] = special(static_cast<std::uint32_t>(kind)) ? kind : 0xFF;
    return 0;
}

}  // namespace dw4ce::unique
