#pragma once
// Sixteen bodyguard units instead of four, Xtreme Legends only (dw4ce_guards.cpp)

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::guards {

void forget(), main_menu(), written();  // a save is taken; the main menu; the game writes a save
void name_drawn(ps2::Cpu &), name_painted(ps2::Cpu &);
std::uint32_t unit_at(ps2::Cpu &), next(ps2::Cpu &), edit_begins(ps2::Cpu &), edit_input(ps2::Cpu &), edit_drawn(ps2::Cpu &), edit_places(ps2::Cpu &);

}
