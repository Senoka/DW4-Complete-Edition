// Dynasty Warriors 4 Complete Edition: threads of the PC that help the game's one thread with work that falls into independent pieces.
#pragma once

#include <cstdint>

namespace dw4ce::crew {

constexpr std::uint32_t kMost = 8;  // workers at most, the caller included

// How many work together, the caller included. 1: nobody helps (DW4_CREW=0, or a processor with too few cores)
std::uint32_t size();

// Does job(0) to job(count - 1), each once, in any order, and comes back when all are done. `worker` is 0 for the caller and otherwise the
// helper's number, below size(). At most 65000 jobs. Only for the emulation thread.
void run(std::uint32_t count, void (*job)(std::uint32_t index, std::uint32_t worker));

}  // namespace dw4ce::crew
