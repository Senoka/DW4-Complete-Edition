// How the characters of Samurai Warriors move and use their Musou (dw4ce_swmoves.cpp)
#pragma once

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::swmoves {
std::uint32_t buttons(ps2::Cpu &), stick(ps2::Cpu &), each_frame(ps2::Cpu &), flash(ps2::Cpu &), still(ps2::Cpu &), follows(ps2::Cpu &), way(ps2::Cpu &), struck(ps2::Cpu &), hurt(ps2::Cpu &), gains(ps2::Cpu &);
std::uint32_t reach(ps2::Cpu &, std::uint32_t man);  // how long the weapon of this man is, where the game has chosen it
bool begins_now();  // one of them has just begun his Musou: there is no pause for that in Samurai Warriors
bool lasts(std::uint32_t player);  // his Musou
bool anybody();                    // somebody's
bool close_up();     // the camera is in one of the cuts of a true Musou
void forget();      // a battle is set up
}  // namespace dw4ce::swmoves
