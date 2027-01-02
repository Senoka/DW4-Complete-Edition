// More memory when the console's is full.
//
// Both games hand out the memory of the PS2 with two routines of their own (one for an aligned place), and when nothing is left they get address 0 and load the file
// there all the same: over the variables of the raised limits, among others. The original battles fit. Those with UNIQUE OFFICERS have more kinds of moves and
// more figures, and the largest of them (Yi Ling, after a battle was continued or with some characters) did not: they froze or ended the program.
//
// So whatever the game's memory has no room for gets a place in a reserve behind it. As long as everything fits nothing is different. The list of what is in
// use is in the game's memory too, so that saved states have it.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_swguards.hpp"
#include "dw4ce_figures.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace dw4ce::reserve {

using namespace ps2;

namespace {

constexpr std::uint32_t kBegin = kWidePagesMore + kWidePagesMoreSize, kEnd = dw4ce::own::kAll[0].at;  // the second 128 MB, but for the last 1.5 (kinds in dw4ce_addresses.hpp)
constexpr std::uint32_t kMark = 0x45565352, kCount = kBegin + 4, kBlocks = kBegin + 16, kMostBlocks = 60000;  // each block: where, how large; by address
constexpr std::uint32_t kFiles = kBegin + 0x80000, kMostFiles = 4096, kFilesCount = kBegin + 8, kFilesLinked = kBegin + 12, kFirst = kFiles + kMostFiles * 16;
static_assert(kBlocks + kMostBlocks * 8 <= kFiles);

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

std::uint32_t pieces() { return count(); }

std::uint32_t take(std::uint32_t size, std::uint32_t align) { return place(size, align); }

// The game makes its list of free memory (s0 bytes): at the start of either program. DW4_LESS_MEMORY=<bytes>, for tests: so much less of it
std::uint32_t made(Cpu &c) {
    if (const char *less = std::getenv("DW4_LESS_MEMORY")) c.r[16].sd[0] -= std::atoi(less) & ~15;
    // DW4_LESS_ROOM=<bytes>, for tests: so small is the room of the raised limits (18 MB): its first block is made here instead of at the first request (0x5E00048)
    if (const char *room = std::getenv("DW4_LESS_ROOM"); room && running() == Game::Xl) st32(0x5EFF000, 0x2000000), st32(0x2000000, static_cast<std::uint32_t>(std::atoi(room)) & ~15u), st32(0x2000004, 0), st32(0x2000008, 0), st32(0x200000C, 0x52414D31);
    if (running() == Game::Xl) figures::rows_here(), swguards::tables(true);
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
    static std::uint32_t told = 0;  // once for every megabyte
    if (at && used < told) told = used >> 20 << 20;
    if (at && told && used < told + (1u << 20)) return c.r[2].sd[0] = static_cast<std::int32_t>(at), 0;
    told = std::max(used, 1u);
    std::fprintf(stderr, at ? "[memory] the console's is full: %u bytes from the reserve, %u in use there (frame %llu)\n" : "[memory] no room for %u bytes, %u in use in the reserve (frame %llu)\n", g_size, used,
                 static_cast<unsigned long long>(frame_count()));
    c.r[2].sd[0] = static_cast<std::int32_t>(at);
    return 0;
}

// 0x5E000F4: the raised limits' own 18 MB (a1 bytes, from 0x2000000 on) are full; the game would take address 0
std::uint32_t patch_full(Cpu &c) {
    const std::uint32_t at = c.r[5].w[0] ? place(c.r[5].w[0], 16) : 0;
    if (!at) return 0;
    static std::uint32_t times = 0;
    if (++times % 200 == 1) std::fprintf(stderr, "[memory] the room of the raised limits is full: %u bytes from the reserve, %u times so far (frame %llu)\n", c.r[5].w[0], times, static_cast<unsigned long long>(frame_count()));
    c.r[2].sd[0] = static_cast<std::int32_t>(at);
    return c.r[31].w[0] | 1u;
}

void give(std::uint32_t at) {
    const std::uint32_t n = count();
    for (std::uint32_t i = 0; i < n; ++i) {
        if (ld32(kBlocks + i * 8) != at) continue;
        for (std::uint32_t k = i + 1; k < n; ++k) st64(kBlocks + k * 8 - 8, ld64(kBlocks + k * 8));
        st32(kCount, n - 1);
        break;
    }
}
std::uint32_t freed(Cpu &c) {
    const std::uint32_t at = c.r[4].w[0];
    // Only what came from here. Between the console's 32 MB and this there is another one who hands out memory, the raised limits' own at 0x5E00000, and it
    // hangs on the same routine: 1.4.3 answered for its pieces too, so they were never free again. The list of officers lost its figures after 13 of them.
    if (at < kBegin || at >= kEnd) return 0;
    give(at);
    return c.r[31].w[0] | 1u;
}

// The files a battle needs are put in a list first, sector, size and place, and then read in the order of the disc. The list has 304 lines in Xtreme Legends
// (0x452010) and 512 in Empires; one more was left out without a word, and its place stayed empty. Yi Ling with unique officers comes to 292. What does not
// fit is kept here, and goes before the first of the game's when the reading begins (each line has the next one's place at its end).
//
// 0x130184 (Empires 0x1304A4): v1 how many there are, v0 the place, s0 and s1 the size and the file's line in the table of all files
std::uint32_t file_queued(Cpu &c) {
    static const std::uint32_t test = [] { const char *v = std::getenv("DW4_SHORT_QUEUE"); return v ? static_cast<std::uint32_t>(std::atoi(v)) : 0u; }();  // for tests: so few lines
    const bool xl = running() == Game::Xl;
    const std::uint32_t most = test ? test : xl ? 0x130 : 0x200;
    if (c.r[3].w[0] < most) return 0;
    if (ld32(kFilesLinked)) st32(kFilesCount, 0), st32(kFilesLinked, 0);
    const std::uint32_t n = ld32(kFilesCount), at = kFiles + n * 16;
    if (n < kMostFiles) {
        st32(at, ld32(xl ? 0x453320 + c.r[16].w[0] : 0x4B9AA0 + c.r[17].w[0])), st32(at + 4, c.r[xl ? 17 : 16].w[0]), st32(at + 8, c.r[2].w[0]), st32(at + 12, 0);
        st32(kFilesCount, n + 1);
    } else std::fprintf(stderr, "[memory] no line for a file\n");
    c.r[3].sd[0] = 0x7FFF;  // the game's own list is full: it goes on
    return 0;
}

// 0x130490 (Empires 0x1308E0): the game's lines are linked, t0 (t2) is the first
std::uint32_t files_linked(Cpu &c) {
    const std::uint32_t n = ld32(kFilesCount), first = running() == Game::Xl ? 8 : 10;
    if (!n || ld32(kFilesLinked)) return 0;
    for (std::uint32_t i = 0; i < n; ++i) st32(kFiles + i * 16 + 12, i + 1 < n ? kFiles + (i + 1) * 16 : c.r[first].w[0]);
    c.r[first].sd[0] = kFiles, st32(kFilesLinked, 1);
    std::fprintf(stderr, "[memory] %u files more than the game's list holds\n", n);
    return 0;
}

}  // namespace dw4ce::reserve
