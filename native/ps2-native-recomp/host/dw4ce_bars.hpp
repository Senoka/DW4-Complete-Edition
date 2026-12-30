#pragma once

#include <cstdint>

namespace ps2 {
struct Cpu;
}

// ALLY BARS and SQUAD BARS (dw4ce_bars.cpp)
namespace dw4ce::bars {
constexpr int kPanel = 72;  // how wide our bar is; its middle is over the head (dw4ce_wide.cpp keeps it there)
void decide(std::uint32_t who, bool asked, bool &bar);
std::uint32_t asked_empires(ps2::Cpu &), point(ps2::Cpu &), bar(ps2::Cpu &), name(ps2::Cpu &), point_empires(ps2::Cpu &), bar_empires(ps2::Cpu &), name_empires(ps2::Cpu &);
}  // namespace dw4ce::bars
