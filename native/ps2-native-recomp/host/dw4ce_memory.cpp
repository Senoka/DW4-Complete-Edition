// More memory when the console's is full.
//
// Both games hand out the memory of the PS2 with two routines of their own (one for an aligned place), and when nothing is left they get address 0 and load the file
// there all the same: over the variables of the raised limits, among others. The original battles fit. Those with UNIQUE OFFICERS have more kinds of moves and
// more figures, and the largest of them (Yi Ling, after a battle was continued or with some characters) did not: they froze or ended the program.
//
// So whatever the game's memory has no room for gets a place in a reserve behind it. As long as everything fits nothing is different. The list of what is in
// use is in the game's memory too, so that saved states have it.
#include "dw4ce.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <cstdio>
#include <cstdlib>

namespace dw4ce::reserve {

using namespace ps2;

namespace {

constexpr std::uint32_t kBegin = 0x3A00000, kEnd = 0x3E00000;  // behind the room of the far models (dw4ce_models.cpp)
constexpr std::uint32_t kMark = 0x45565352, kCount = kBegin + 4, kBlocks = kBegin + 16, kMostBlocks = 8000, kFirst = kBegin + 0x10000;  // each block: where, how large; by address
static_assert(kBlocks + kMostBlocks * 8 <= kFirst);

std::uint32_t g_align = 0, g_size = 0;  // what is being asked for

std::uint32_t count() { return ld32(kBegin) == kMark ? ld32(kCount) : 0; }

std::uint32_t place(std::uint32_t size, std::uint32_t align) {
    const std::uint32_t n = count();
    if (n >= kMostBlocks || size > kEnd - kFirst) return 0;
    if (align < 64) align = 64;
    std::uint32_t at = kFirst, i = 0;
    for (;; ++i) {
        at = (at + align - 1) / align * align;
        const std::uint32_t until = i < n ? ld32(kBlocks + i * 8) : kEnd;
        if (at + size <= until) break;
        if (i >= n) return 0;
        at = until + ld32(kBlocks + i * 8 + 4);
    }
    for (std::uint32_t k = n; k > i; --k) st64(kBlocks + k * 8, ld64(kBlocks + k * 8 - 8));
    st32(kBlocks + i * 8, at), st32(kBlocks + i * 8 + 4, size);
    st32(kBegin, kMark), st32(kCount, n + 1);
    return at;
}

}  // namespace

// The game makes its list of free memory (s0 bytes): at the start of either program. DW4_LESS_MEMORY=<bytes>, for tests: so much less of it
std::uint32_t made(Cpu &c) {
    if (const char *less = std::getenv("DW4_LESS_MEMORY")) c.r[16].sd[0] -= std::atoi(less) & ~15;
    return st32(kBegin, kMark), st32(kCount, 0), 0;
}

// DW4_ALL_RESERVE=1, for tests: everything from the reserve
std::uint32_t asked(Cpu &c, std::uint32_t align, std::uint32_t size) {
    static const bool all = std::getenv("DW4_ALL_RESERVE") != nullptr;
    g_align = align, g_size = size;
    const std::uint32_t at = all && size ? place(size, align) : 0;
    if (!at) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(at);
    static std::uint32_t times = 0;
    if (++times % 100 == 1) std::fprintf(stderr, "[memory] test: %u requests from the reserve, %u blocks in use\n", times, count());
    return c.r[31].w[0] | 1u;
}
std::uint32_t wanted(Cpu &c) { return asked(c, c.r[4].w[0], c.r[5].w[0]); }
// The other routine: a0 bytes, wherever they are
std::uint32_t wanted_anywhere(Cpu &c) { return asked(c, 16, c.r[4].w[0]); }

// The end of both routines, v0 the answer
std::uint32_t given(Cpu &c) {
    if (c.r[2].w[0] || !g_size) return 0;
    const std::uint32_t at = place(g_size, g_align);
    std::uint32_t used = 0;
    for (std::uint32_t i = 0; i < count(); ++i) used += ld32(kBlocks + i * 8 + 4);
    std::fprintf(stderr, at ? "[memory] the console's is full: %u bytes from the reserve, %u in use there (frame %llu)\n" : "[memory] no room for %u bytes, %u in use in the reserve (frame %llu)\n", g_size, used,
                 static_cast<unsigned long long>(frame_count()));
    c.r[2].sd[0] = static_cast<std::int32_t>(at);
    return 0;
}

std::uint32_t freed(Cpu &c) {
    const std::uint32_t at = c.r[4].w[0];
    if (at < kBegin || at >= kEnd) return 0;
    const std::uint32_t n = count();
    for (std::uint32_t i = 0; i < n; ++i) {
        if (ld32(kBlocks + i * 8) != at) continue;
        for (std::uint32_t k = i + 1; k < n; ++k) st64(kBlocks + k * 8 - 8, ld64(kBlocks + k * 8));
        st32(kCount, n - 1);
        break;
    }
    return c.r[31].w[0] | 1u;
}

}  // namespace dw4ce::reserve
