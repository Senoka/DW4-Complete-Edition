#pragma once
// GATE WALLS: a player may go through the gates that reinforcements come from (dw4ce_gates.cpp)

#include <cstdint>

namespace ps2 {
struct Cpu;
}

namespace dw4ce::gates {
std::uint32_t steps(ps2::Cpu &);  // a hook: a player, or a horse with a player on it, has made a step, and the walls are asked about it
}  // namespace dw4ce::gates
