#pragma once

#include <cstdint>

namespace ps2 {
struct Cpu;
}

// A force of several squads in place of the bodyguards (dw4ce_force.cpp). In Xtreme Legends; for Empires see dw4ce_force_where.hpp
namespace dw4ce::force {
bool on();
bool is_mine(std::uint32_t who);  // a character of one of the player's squads
bool one_of(std::uint32_t squad);  // one of the player's squads
void forget();      // the main menu
void battle_won();
const char *unit_name(int unit);
bool lent(std::uint32_t id);   // does an officer who leads a squad have this weapon of the inventory?
void leaders_armed();          // a battle is about to put together which moves it needs
bool leader_shown(std::uint32_t &at);  // for tests
void overview_sent(ps2::Cpu &);  // the results begin
std::uint32_t rows_ready(ps2::Cpu &), orders(ps2::Cpu &), bar_asked(ps2::Cpu &), bar_coloured(ps2::Cpu &), last_row(ps2::Cpu &), leader_goes(ps2::Cpu &), right_up_to_it(ps2::Cpu &), overview_name(ps2::Cpu &), guards_page(ps2::Cpu &), archers_walk(ps2::Cpu &), may_enter(ps2::Cpu &), middle_saved(ps2::Cpu &), briefing_over(ps2::Cpu &), set_up(ps2::Cpu &), page(ps2::Cpu &);
void page_drawn(ps2::Cpu &);
std::uint32_t guard_speaks(ps2::Cpu &), news(ps2::Cpu &);
void hit(std::uint32_t by, std::uint32_t whom, bool fell);  // for the log: how the leaders do
void thinks(std::uint32_t member);                    // this one is about to look at his enemy
std::uint32_t between_thoughts(ps2::Cpu &), full_thought(ps2::Cpu &), abilities(ps2::Cpu &);
bool help_text(ps2::Cpu &);
}  // namespace dw4ce::force
