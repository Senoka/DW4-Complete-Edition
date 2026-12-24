#pragma once

#include "cpu.hpp"

#include <cstdint>

// The game's own translated routines on other threads of this PC.
//
// The console worked everything out one after another on its one main processor. Where a routine is called again and again for things that
// have nothing to do with each other (the pose of each of 400 people), the calls can run side by side. Each thread gets a processor of its
// own for that: registers, a stack, vector unit 0 with its data memory. They all share the main memory, so the caller has to know that the
// calls neither write what another one reads nor touch hardware, and that nothing else runs meanwhile.
//
// vcallms() finds the vector unit of a side processor through side_call(), which notes for its thread which one it is running. Not every Cpu
// that is not g_cpu is a side processor.

namespace ps2 {

struct SideCpu {
    Cpu cpu;
    alignas(16) std::uint8_t vu0_data[4096];
};

// On the emulation thread, before the others start: is the vector unit 0 program at this address the compiled one with this key? Its
// address is remembered for the side processors. They may only start programs this was asked for since the last upload of vector unit code.
bool side_program(std::uint32_t address, std::uint64_t key);

// Registers and vector unit as the main processor has them now
void side_copy(SideCpu &side);

// Calls a routine and comes back when it returns to `back` (an address that is translated code). The answer is how many cycles it took,
// or -1 when it went somewhere else.
std::int64_t side_call(SideCpu &side, std::uint32_t routine, std::uint32_t back);

}  // namespace ps2
