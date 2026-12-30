// FPS DISPLAY (asked for on GitHub, 2026-12-30): how many pictures a second are shown, and the longest any of them took in the last second, at the top in the middle, in the games' own font.
// The window counts them (window.cpp). Drawn by both games where the drawing list of a picture is closed (Xtreme Legends 0x12E830, Empires 0x12EA60), so it stands on every page.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace dw4ce::fps {

using namespace ps2;

namespace {
std::atomic<int> g_pictures{0}, g_longest{0};  // the longest in tenths of a millisecond
constexpr std::uint32_t kPackets = own::kFps.at, kRoom = 0x780,  // behind both a text of dw4ce_pause.cpp
                         kLetter = 144;
}  // namespace

void counted(double pictures, double longest_ms) {
    g_pictures = static_cast<int>(pictures + 0.5), g_longest = static_cast<int>(longest_ms * 10 + 0.5);
    static const bool told = std::getenv("DW4_FPS_LOG") != nullptr;  // for tests
    if (told) std::fprintf(stderr, "[fps] %d, the longest %.1f ms\n", g_pictures.load(), longest_ms);
}

std::uint32_t drawn(Cpu &) {
    if (!settings().fps_shown) return 0;
    const std::uint32_t buffer = ld32(draw::kBuffer) & 1, list = draw::draw_list();
    const std::uint64_t font = ld64(draw::font_at());
    if (!font || !ld32(list)) return 0;  // the game has only just begun
    const int longest = g_longest;
    const std::string said = std::to_string(g_pictures.load()) + " FPS  " + std::to_string(longest / 10) + "." + std::to_string(longest % 10) + " ms";
    draw::Packet p(kPackets + buffer * kRoom);
    int wide = 0;
    for (const char ch : said) wide += draw::advance(ch);
    int x = 320 - wide / 2;
    for (const char ch : said) {
        const int n = ch - 0x20;
        if (n && p.at + kLetter <= p.start + kRoom) draw::sprite(p, font, {n % 16 * 16, n / 16 * 20, 16, 20}, {x, 1, 16, 20}, 0x80, 0xFFFF, true, 0x40C0C0);
        x += draw::advance(ch);
    }
    const std::uint32_t quads = p.close();
    // what is still open in the list is closed first, as the game's 0x102D10 does
    std::uint32_t to = ld32(list);
    for (; to & 12; to += 4) st32(to, 0);
    if (const std::uint32_t open = ld32(list + 8)) st32(open, ld32(open) + ((to - open) >> 4) - 1), st32(list + 8, 0);
    st32(to, 0x30000000u | quads), st32(to + 4, p.start), st32(to + 8, 0), st32(to + 12, 0), st32(list, to + 16);
    return 0;
}

}  // namespace dw4ce::fps
