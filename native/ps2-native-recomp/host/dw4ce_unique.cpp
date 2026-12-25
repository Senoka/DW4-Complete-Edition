// UNIQUE OFFICERS (SETTINGS): the better known of the officers without a face of their own fight with the weapon and the moves of a character that suit them,
// Zhang Jiao's brothers with the fans of Sima Yi and Zhuge Liang, the chiefs of the Nanman with Gan Ning's sword. Who gets whose, and why, is in
// mods/unique_officers.txt.
//
// In both games an officer's record says which moves he has and which kind of weapon, and a battle loads what the records of those who fight in it ask for,
// so nothing else is needed than other numbers there. They are changed between battles only: what a running one has loaded stays right. A battle has room for
// every kind of moves there is in Xtreme Legends, and for 47 in Empires; one that would come close to that gets the plain ones.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"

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

}  // namespace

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
    if (!wanted()) {
        looks::battle(c, false);
        return 0;
    }
    static const bool many = std::getenv("DW4_MANY_KINDS") != nullptr;  // for tests: everybody without a face of his own has the moves of another character
    for (std::uint32_t i = 0, n = ld32(of().records + 4); many && running() == Game::Xl && i < n; ++i)
        if (const std::uint32_t at = ld32(of().records) + i * of().size; ld8(at + kMoves) >= 44) st8(at + kMoves, static_cast<std::uint8_t>(i % 42)), st8(at + of().weapon, static_cast<std::uint8_t>(i % 42));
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

}  // namespace dw4ce::unique
