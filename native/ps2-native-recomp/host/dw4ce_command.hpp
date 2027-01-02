#pragma once

#include <cstdint>

namespace ps2 {
struct Cpu;
}

// COMMAND, the page that was UNIT INFO in the pause of a battle: officers of one's own side are told what to do (dw4ce_command.cpp)
namespace dw4ce::command {
constexpr int kDepth = 0xFFDD;        // of the order over an officer's name, nothing else is there (dw4ce_wide.cpp keeps it in the middle)
std::uint32_t page(ps2::Cpu &), page_empires(ps2::Cpu &), title_empires(ps2::Cpu &);  // the page goes round, once a picture
extern const std::uint32_t kEmpiresLoop, kEmpiresPicture;  // where it goes round in Empires (dw4ce_empires.cpp: the setup looks for such places there)
void drawn(const ps2::Cpu &);         // the last a page draws
bool help_text(ps2::Cpu &);           // the line of buttons
void every_picture(ps2::Cpu &);       // the squads are about to think
std::uint32_t may_enter(ps2::Cpu &);  // may a squad enter the next piece of land
void stage_orders(ps2::Cpu &);        // the stage is about to give squads other orders, by what they do now
void begins();                        // a battle is set up
void saved(const ps2::Cpu &);         // a battle is about to be written down
void forget();                        // the main menu
void every_frame();                   // between two pictures
}  // namespace dw4ce::command
