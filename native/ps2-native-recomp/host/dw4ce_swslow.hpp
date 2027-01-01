// The others are slow while a character of Samurai Warriors uses his Musou (dw4ce_swslow.cpp)
#pragma once

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::swslow {
std::uint32_t begins(ps2::Cpu &), goes_on(ps2::Cpu &), sounds(ps2::Cpu &), steps(ps2::Cpu &), walks(ps2::Cpu &), rides(ps2::Cpu &);
std::uint32_t before_ground(ps2::Cpu &), after_ground(ps2::Cpu &), stands(ps2::Cpu &), flies(ps2::Cpu &), throws(ps2::Cpu &), shoots(ps2::Cpu &), meets(ps2::Cpu &), struck(ps2::Cpu &);
}  // namespace dw4ce::swslow
