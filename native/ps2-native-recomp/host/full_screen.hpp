#pragma once
// Full screen, for a game's own menu: `wanted` is what the menu or the settings ask for (the window's thread takes it up: window.cpp), `now` what the window is.
// 0 a window, 1 the picture over the whole screen as the desktop has it, 2 exclusive: the screen itself is set for the game (its size and how often it shows a picture)
#include <atomic>
#include <vector>

namespace full_screen {
constexpr int kWindow = 0, kFull = 1, kExclusive = 2;
inline std::atomic<int> wanted{-1};  // -1: nobody has asked
inline std::atomic<int> now{-1};     // -1: there is no window
inline std::atomic<int> width{0}, height{0}, hertz{0};              // what exclusive asks for; 0: the desktop's size, and the best rate for 60 pictures a second
inline std::atomic<int> set_width{0}, set_height{0}, set_hertz{0};  // and what the screen was set to
inline std::atomic<bool> again{false};  // exclusive is on already and is to be set anew, to another size or rate
struct Mode { int w = 0, h = 0, hz = 0; };
inline std::vector<Mode> modes;               // what the screen can be set to, the largest first; the window's thread writes it once and then says so:
inline std::atomic<bool> modes_known{false};
inline void set(int mode) { wanted = mode; }
inline int mode(int otherwise) {  // what was asked for last, else what is
    const int w = wanted, n = now;
    return w >= 0 ? w : n >= 0 ? n : otherwise;
}
}  // namespace full_screen
