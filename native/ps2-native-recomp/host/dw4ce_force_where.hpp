#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2 {
struct Cpu;
}

// The player's squads are led by the same code in Xtreme Legends and in Empires (dw4ce_force.cpp, dw4ce_gear.cpp): both games come from one source, and a squad has the same record, the same
// flags and the same states in both. Only the routines lie elsewhere. What is Empires' alone (which soldiers it has, how its battles are set up, the page) is in dw4ce_empires_force.cpp.
namespace dw4ce::force {

struct Where {
    // squads; the first argument is always the squad's record
    std::uint32_t state_given;                // (squad, state): its people begin anew
    std::uint32_t step;                       // (squad, which)
    std::uint32_t goes_along;                 // (squad, 1)
    std::uint32_t target_now, target_given;   // (squad, squad)
    std::uint32_t to_point;                   // (squad; x, z)
    std::uint32_t players_squad;              // (player)
    std::uint32_t can_stand;                  // (x z): is there ground
    std::uint32_t in_the_way;                 // (x 0 z 0, x 0 z 0): is a wall between the two places
    std::uint32_t next_cell;                  // (from, to, which comes next)
    // people; the first argument is the member record
    std::uint32_t walks_to;                   // (member, x z)
    std::uint32_t does, lies, place;          // (member): what he is doing; does he lie on the ground; where he is
    std::uint32_t cell_of, seen;              // (member), (what that says): does a player see this piece of land
    std::uint32_t enemy_near;                 // (member)
    std::uint32_t looks_round, large_cell, small_cell;
    std::uint32_t duel_between, duel_thought; // how the enemy in a duel thinks
    std::uint32_t able_now, duel_able;        // where it stands what the one who thinks is able to (0: relative to the game's own pointer); the duel's table of it, by skill
    // the battle
    std::uint32_t there;                      // a bit for each player
    std::uint32_t order;                      // the order for the squads, a byte for each player, 0x20 apart
    std::uint32_t may_enter;                  // the answer of the game's routine that lets a squad into a piece of land
    std::uint32_t archers;                    // where the archers' routine goes on for those who are on the way
};
extern const Where kEmpiresWhere;  // dw4ce_empires_force.cpp
const Where &where();

// For dw4ce_empires_force.cpp: the squads of the battle that runs
namespace inside {
void begin(bool manual);           // a battle is set up, nobody is there yet; the player has the Bodyguard Manual
void add(std::uint32_t squad, std::uint8_t row, int unit, std::uint32_t who, std::uint32_t leader);  // who: the player's officer; leader: the record of the officer who leads it, 0xFFFF one of its own
std::size_t many();
void green(std::uint32_t packet, std::uint32_t who);  // the life bar of one of ours
}  // namespace inside

// Empires (dw4ce_empires_force.cpp)
namespace empires {
bool on();
void forget();       // the main menu
void words_every_frame();
void words_sent(int which), words_entry(std::uint32_t entry);  // the picture of an entry and of a title go to their places on the sheet: 0 BODYGUARDS, 1 COMMAND (dw4ce_command.cpp); an entry is told where its own is
std::uint32_t tables_there(ps2::Cpu &), written(ps2::Cpu &), commanders_there(ps2::Cpu &), groups_made(ps2::Cpu &), soldier_of(ps2::Cpu &), leader_of(ps2::Cpu &), every_picture(ps2::Cpu &);
std::uint32_t created(ps2::Cpu &), struck(ps2::Cpu &), far_blow(ps2::Cpu &), far_beaten(ps2::Cpu &), far_leader(ps2::Cpu &), bar_coloured(ps2::Cpu &);
std::uint32_t briefing_made(ps2::Cpu &), title_drawn(ps2::Cpu &), asked(ps2::Cpu &), page(ps2::Cpu &), drawn(ps2::Cpu &), briefing_over(ps2::Cpu &), set_up(ps2::Cpu &), cleared(ps2::Cpu &);
}  // namespace empires

}  // namespace dw4ce::force
