// Names and life bars over the heads of officers. Both games begin them at the head: a name of 90 lines across stands 45 beside whom it belongs to. Here their
// middle is above the head, by moving the place they begin at. In 16:9 they are drawn 3/4 as wide from that place on (dw4ce_wide.cpp), so it moves as much less.
// ORIGINAL GAME leaves them where they were.
#include "dw4ce.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <string>

namespace dw4ce::tags {

using namespace ps2;

namespace {

constexpr std::uint32_t kEditedNames = 0x160;
constexpr int kBarWide = 88, kCell = 128;  // what is in a bar; the picture a name has
std::uint32_t g_x = 0;  // where the head is, between a name and its bar

int name_width(const Cpu &c, std::uint32_t name) {
    const bool empires = running() == Game::Empires;
    std::uint32_t at = 0;
    if (name < kEditedNames) at = ld32((empires ? 0x397A10u : 0x3345B0u) + name * 4);
    else if (name < kEditedNames + 4) at = empires ? 0x4D7520 + (name - kEditedNames) * 24 : 0x464578 + (name - kEditedNames) * 64 + 0x34;
    if (at < 0x100000 || at >= 0x2000000) return 0;
    int w = 0;
    if (empires) {
        Guest g(c);
        g.arg(0, at), g.arg(1, 640), g.arg(2, 0x12), g.arg(3, g.scratch), g.call(0x138520);
        w = static_cast<int>(ld32(g.scratch));
    } else {
        for (std::uint32_t i = 0; i < 24 && ld8(at + i); ++i) w += draw::advance(static_cast<char>(ld8(at + i)));
    }
    return std::clamp(w, 0, kCell);
}

std::uint32_t begins(int wide) {
    const int half = g_options.widescreen ? wide * 6 : wide * 8;  // in sixteenths of a dot
    return g_x - static_cast<std::uint32_t>(half);
}

}  // namespace

// a2 the name, t1 where the place is (x and y in sixteenths): 0x19B080, in Empires 0x196060
std::uint32_t name(Cpu &c) {
    if (!complete_edition() || chosen().original) return 0;
    g_x = ld32(c.r[9].w[0]);
    st32(c.r[9].w[0], begins(name_width(c, c.r[6].w[0])));
    return 0;
}

// t2 the same place, right behind the name: 0x19AEA0, in Empires 0x195E90
std::uint32_t bar(Cpu &c) {
    if (!complete_edition() || chosen().original) return 0;
    st32(c.r[10].w[0], begins(kBarWide));
    return 0;
}

}  // namespace dw4ce::tags
