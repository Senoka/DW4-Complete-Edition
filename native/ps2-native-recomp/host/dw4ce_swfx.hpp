#pragma once
// How the attacks of the characters of Samurai Warriors look (dw4ce_swfx.cpp)

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::swfx {

bool on();                                           // sw1_fx.bin is there and nothing went wrong
bool draws(std::uint32_t man, std::uint32_t which);  // the look of the which-th thing this one of the 19 throws is made here
std::uint32_t moves(ps2::Cpu &), drawn(ps2::Cpu &);  // hooks: once in every picture; in every view
// He (a character of the battle) gathers strength for a charge attack: the smoke at both hands, asked for anew in every picture; null: no more
bool hands(ps2::Cpu &, std::uint32_t who, const float *right, const float *left);
// The ring that closes round him with every press of a long charge: where he stands, how large (1 to 3)
void ring(ps2::Cpu &, std::uint32_t man, const float *at, std::uint32_t size);
// The ribbon behind a weapon: DW4 has made it (its packet for the card), the colours are theirs: 0 a charge, 1 a blow, 2 the Musou. False: DW4 shall draw it itself
bool ribbon(std::uint32_t packet, std::uint32_t sort);
// A Musou: 0 it begins, 1 the sign in the stance behind that, 2 the last blow of the true one. level: 1 normal, 2 true. False: DW4's own looks
bool musou(ps2::Cpu &, std::uint32_t player, std::uint32_t what, std::uint32_t level);
void stands(ps2::Cpu &);                             // once in every picture while time stands still: only the effects go on
void clear();                                        // a battle begins or ends

}
