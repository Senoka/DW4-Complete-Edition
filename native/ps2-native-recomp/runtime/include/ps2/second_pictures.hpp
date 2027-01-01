#pragma once

#include <cstdint>
#include <vector>

// Pictures of another game in the middle of this one's drawing: they lie in a graphics memory of their own on the processor's side, and only what a shape needs is sent to
// the card, to a place the game that runs loads anew in every picture anyway. The other game's drawing stands between two writes to kRegister: the number set() gave, and 0.
// In between every TEX0 is taken for one of the other graphics memory; behind the second the chip is set as it was before the first. (runtime/src/gs/gs.cpp, second)
namespace ps2::second {

inline constexpr std::uint32_t kRegister = 0x66;  // no register of the real chip has this number

struct Picture {
    const std::uint8_t *from;
    std::uint32_t place, memory_width, format, x, y, width, height;  // as BITBLTBUF, TRXPOS and TRXREG name them
};

// Emulation thread: these are all of them; `first` and `pages` (of 8 KB) are the place on the card. The answer is for kRegister and never 0
// Where the other game reads the picture it draws itself (TEX0 with the place `their_frame`, all 32 bits of a dot), it gets this game's, at `frame`
std::uint64_t set(const std::vector<Picture> &pictures, std::uint32_t first, std::uint32_t pages, std::uint32_t their_frame, std::uint32_t frame);

}
