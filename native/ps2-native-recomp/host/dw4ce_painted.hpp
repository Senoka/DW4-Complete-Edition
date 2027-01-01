// The shadows that are painted into the ground (dw4ce_painted.cpp)
#pragma once

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::painted {
std::uint32_t new_ground(ps2::Cpu &);  // hook: the land of a battle is there
void every_frame();                    // after the settings of the effects are known
void loaded();                         // another moment of the game was loaded
void forget();                         // the battle is over
}  // namespace dw4ce::painted
