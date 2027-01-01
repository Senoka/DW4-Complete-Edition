#pragma once
// A clash: two officers' weapons are locked, and both press the attack button (dw4ce_clash.cpp)

#include <cstdint>

namespace ps2 {
struct Cpu;
}

namespace dw4ce::clash {
constexpr std::uint32_t kDepth = 0xFFCE;  // of the bar: no display of the games lies there, and dw4ce_wide.cpp knows it by that
std::uint32_t camera_moves(ps2::Cpu &);  // a hook: the camera of a player (a0 his record) is about to be moved on, once in every step of the game
bool flies_through(const ps2::Cpu &);    // somebody (a0) is about to meet somebody else (a1) with a blow (a2): whether that is only a body our shockwave has thrown, which is to take nothing
std::uint32_t list_closes(ps2::Cpu &);   // a hook: the drawing list of a picture is about to be closed
}  // namespace dw4ce::clash
