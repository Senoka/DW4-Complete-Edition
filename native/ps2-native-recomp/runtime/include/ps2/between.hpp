#pragma once

#include <cstdint>

// FPS UNLOCK: more pictures than the 60 a second in which the game moves. The game itself is left alone. Everything it sends for a picture is
// kept (gs/between.inl), its parts are found again in the picture before, and it is drawn several times, with every corner at its place between the two.
//
// People are not looked for but known: a game's part of the runner writes who comes next into the upper half of a TEST register (person()), which the
// chip does not look at, and hands over the camera of every view (ps2/enhance.hpp).
namespace ps2::between {

inline constexpr int kMostPictures = 8;       // for one frame of the game

void set(int pictures);                       // any thread: the most for one frame of the game; 0 and 1: off
bool on();                                    // any thread: people and cameras have to be marked

inline std::uint32_t person(std::uint32_t who) { return 0x80000000u | who; }  // the upper word of the TEST register before somebody's model; who: up to 31 bits

// The emulation thread, before it hands on a picture: when the frame that made it began (steady clock, ns), 0 if nobody keeps time
void frame_started(std::uint64_t ns);

// The window thread, now and then: the screen. `follows`: the game's frame in ns when that is a whole number of refreshes, else 0. `timing` gives a
// recent refresh and the time between two, in ns of the steady clock.
struct Screen {
    double hz = 0;
    std::uint64_t follows = 0;
    bool (*timing)(std::uint64_t &vblank, std::uint64_t &period) = nullptr;
};
void screen(const Screen &s);
void begin_anew();                            // any thread: the window has come back, or stands on another screen: what was slow meanwhile says nothing about now
bool past_screen();                           // the screen is too slow for more than 60: pictures do not wait for it, whatever VSYNC says

int part();                                   // drawing thread: the picture being shown is the game's own (0), or which of those before it (from 1)
int rate();                                   // any thread: how many pictures a second are shown now; 0: only the game's own

}  // namespace ps2::between
