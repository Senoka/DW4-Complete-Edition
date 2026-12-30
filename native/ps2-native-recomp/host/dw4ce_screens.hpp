#pragma once
// The list of resolutions that opens in the GRAPHICS page of both games from FULL SCREEN when EXCLUSIVE is chosen: which row is marked, and what the buttons do.
// Its first row lets the game choose by itself. Who draws it: dw4ce_menu.cpp, dw4ce_empires_menu.cpp.
#include "full_screen.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace dw4ce::screens {
constexpr int kAround = 3;  // rows shown above and below the marked one
inline int g_at = -1;       // the marked row; -1: the list is closed
enum Did { nothing, moved, taken, left };

inline bool is_open() { return g_at >= 0; }
inline int count() { return 1 + static_cast<int>(full_screen::modes.size()); }
inline bool can_open() {
    if (static const char *told = std::getenv("DW4_SCREENS"); told && !full_screen::modes_known) {  // for tests without a window: "3840x2160@60 ..."
        for (const char *p = told; p && *p;) {
            full_screen::Mode m;
            if (std::sscanf(p, "%dx%d@%d", &m.w, &m.h, &m.hz) == 3) full_screen::modes.push_back(m);
            for (; *p && *p != ' '; ++p) {}
            for (; *p == ' '; ++p) {}
        }
        full_screen::modes_known = true;
    }
    return full_screen::modes_known && !full_screen::modes.empty() && full_screen::mode(0) == full_screen::kExclusive;
}
inline std::string said(const full_screen::Mode &m) { return std::to_string(m.w) + " x " + std::to_string(m.h) + ", " + std::to_string(m.hz) + " Hz"; }
inline std::string line(int away) {  // the row so far from the marked one
    const int i = g_at + away;
    return i < 0 || i >= count() ? std::string() : i ? said(full_screen::modes[static_cast<std::size_t>(i - 1)]) : std::string("Automatic");
}
inline bool open() {
    if (!can_open()) return false;
    g_at = 0;
    for (int i = 1; i < count(); ++i)
        if (const auto &m = full_screen::modes[static_cast<std::size_t>(i - 1)]; m.w == full_screen::width && m.h == full_screen::height && m.hz == full_screen::hertz) g_at = i;
    return true;
}
inline int buttons(std::uint32_t pressed, std::uint32_t repeated) {
    if (pressed & 0x1000) return g_at = -1, left;
    if (pressed & 0x4000) {
        const full_screen::Mode m = g_at ? full_screen::modes[static_cast<std::size_t>(g_at - 1)] : full_screen::Mode{};
        full_screen::width = m.w, full_screen::height = m.h, full_screen::hertz = m.hz, full_screen::again = true, full_screen::set(full_screen::kExclusive);
        std::fprintf(stderr, "[window] chosen in the menu: %s\n", g_at ? said(m).c_str() : "automatic");
        return g_at = -1, taken;
    }
    if (repeated & 0x50) {
        const int to = std::clamp(g_at + (repeated & 0x40 ? 1 : -1), 0, count() - 1);
        return to == g_at ? nothing : (g_at = to, moved);
    }
    return nothing;
}
}  // namespace dw4ce::screens
