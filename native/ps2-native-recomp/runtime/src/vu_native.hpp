// Vector programs written by hand in place of the generated ones: same results, several corners at once (vu_native.cpp)
#pragma once

#include "ps2/vu_ops.hpp"

#include <cstdint>

namespace ps2::vu::native {

ProgramFn take(std::uint64_t key, ProgramFn before);  // what to run for this program: the one written by hand, or `before`
void stats();                                          // one line for each at the end of a run

}  // namespace ps2::vu::native
