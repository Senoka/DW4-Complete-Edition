#pragma once
// The six figures of Empires' officer editor in Xtreme Legends (dw4ce_figures.cpp)

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::figures {

bool here();                                  // figures.bin is there
constexpr int kMan = 6, kWoman = 7;           // Xtreme Legends' own two, behind the six of Empires
int of_slot(std::uint32_t i);                 // which of the eight the edited officer in this place is; -1: not known, the old man or woman
void show(std::uint32_t body, int figure);    // from now on body 42 or 43 (0, 1) is this figure; -1: what it is in the game
std::uint32_t place_of(std::uint32_t first, std::uint32_t step, std::uint32_t part);  // where the texture of a part lies; 0: unknown
void rows_here();                             // the table of the bodies' files comes to its new place
void dress(int figure);                       // the body kinds::kFirstFigure + figure is this figure
struct Parts { std::uint16_t models[12], textures[12]; };
Parts parts_become(std::uint32_t body, int figure);          // the parts of body 42 or 43 (0, 1) are this figure's; what they were
void parts_back(std::uint32_t body, const Parts &was);
void battle();                                // a battle begins: the bodies of the players' edited officers
std::uint32_t tone_of(std::uint32_t voice);   // which of Empires' four other voices the man's (42) or the woman's (43) is in this battle, 1 to 4; 0: itself
std::uint32_t tone_cries(ps2::Cpu &, std::uint32_t voice, std::uint32_t which), tone_line(ps2::Cpu &, std::uint32_t number), lines_listed(ps2::Cpu &);
bool file(std::uint32_t &number);             // the number of one of our files becomes one the game can use

}
