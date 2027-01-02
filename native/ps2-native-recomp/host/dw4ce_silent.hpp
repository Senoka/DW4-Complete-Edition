#pragma once
// SKIP SILENT SCENES (dw4ce_silent.cpp)

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::silent {
std::uint32_t scene_xl(ps2::Cpu &), scene_empires(ps2::Cpu &);
}
