#pragma once
// Full screen, for a game's own menu: `wanted` is what the menu or the settings ask for (the window's thread takes it up: window.cpp), `now` what the window is.
#include <atomic>

namespace full_screen {
inline std::atomic<int> wanted{-1};  // -1: nobody has asked
inline std::atomic<int> now{-1};     // -1: there is no window
inline void set(bool on) { wanted = on ? 1 : 0; }
inline bool is(bool otherwise) {     // what was asked for last, else what is
    const int w = wanted, n = now;
    return w >= 0 ? w != 0 : n >= 0 ? n != 0 : otherwise;
}
}  // namespace full_screen
