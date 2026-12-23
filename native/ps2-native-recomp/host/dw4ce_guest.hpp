#pragma once

#include "dw4ce_addresses.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <bit>
#include <cstdint>
#include <utility>

namespace dw4ce {

// A call from a hook into the game's code, on registers of its own
struct Guest {
    static constexpr std::uint32_t kBack = 0x0A7FFFE0u;  // no code is there
    static constexpr std::uint32_t kScratch = 0x100;     // bytes under the game's stack pointer for what a call is given a pointer to
    ps2::Cpu w;
    std::uint32_t scratch;
    explicit Guest(const ps2::Cpu &c) : w(c), scratch((c.r[29].w[0] & ~15u) - kScratch) { w.r[29].sd[0] = static_cast<std::int32_t>(scratch - 0x40); }
    void arg(int i, std::uint32_t value) { w.r[4 + i].sd[0] = static_cast<std::int32_t>(value); }
    void argf(int i, float value) { w.f[12 + i] = std::bit_cast<std::uint32_t>(value); }
    float result() const { return std::bit_cast<float>(w.f[0]); }
    std::uint32_t call(std::uint32_t function) {
        w.budget = 0x40000000;
        w.r[31].sd[0] = static_cast<std::int32_t>(kBack);
        w.pc = function;
        const bool stood = std::exchange(ps2::g_clock_stands, true);  // it runs on a budget of its own: ps2::now() does not move
        while (w.pc != kBack && !(w.pc & ps2::kUnwind)) ps2::dispatch(w, 0, 0);
        ps2::g_clock_stands = stood;
        return w.r[2].w[0];
    }
};

// Whether a wall stands between two places
inline bool wall_between(const ps2::Cpu &c, float ax, float az, float bx, float bz) {
    Guest g(c);
    g.argf(0, ax), g.argf(1, az), g.argf(2, bx), g.argf(3, bz);
    return g.call(here().wall_between) != 0;
}

}  // namespace dw4ce
