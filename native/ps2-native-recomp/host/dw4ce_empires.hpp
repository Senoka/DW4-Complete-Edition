#pragma once

#include "dw4ce.hpp"

#include <cstdint>

// Dynasty Warriors 4 Complete Edition: what the files about Empires' program (SLUS_209.38) share. dw4ce_empires.cpp has the table of its hooks.
namespace dw4ce::empires {

// Its records are somewhat larger than those of Xtreme Legends (0x230 and 0x40)
constexpr std::uint32_t kCharacters = 0x3C7E48, kCharacterCount = 0x3C7E4C, kCharacterSize = 0x240, kMemberSize = 0x4C;
constexpr std::uint32_t kFreeMembers = 0x518190;                         // the head of the list of member records nobody has
constexpr std::uint32_t kFlagsWord = 0x3C8130, kTwoPlayers = 0x100;      // what kind of battle it is

// The raised limits (dw4ce_empires_limits.cpp)
std::uint32_t first_member(), most_people(), people_room(bool two_players, bool both_sides);
void limits_every_frame();
void guest_tables(std::uint32_t styles, std::uint32_t bodies, std::uint32_t officers);  // the tables of moves and bodies lie so much further on, and there are so many more officers
void sheet_every_frame();  // the picture sheet of the weapons, which our menu lies on (dw4ce_empires_menu.cpp)
void sheet_forget();       // a state was loaded: it may have a spoiled one
void limits_forget();  // after a state was loaded, or when the program was just started
std::uint32_t bars_shown(std::uint32_t player);  // where the word is that says whether names and life bars are shown
std::uint32_t tables_made(ps2::Cpu &), memory_wanted(ps2::Cpu &), memory_freed(ps2::Cpu &), member_made(ps2::Cpu &), pair_read(ps2::Cpu &), pair_noted(ps2::Cpu &),
    pairs_cleared_s3(ps2::Cpu &), pairs_cleared_s4(ps2::Cpu &);
std::uint32_t far_asked(ps2::Cpu &), fog_begins(ps2::Cpu &), fog_ends(ps2::Cpu &), level_matrices(ps2::Cpu &), camera_about(ps2::Cpu &), camera_matrices(ps2::Cpu &), cells_begin(ps2::Cpu &),
    cells_row(ps2::Cpu &), buffers_made(ps2::Cpu &);
std::uint32_t squad_radius(ps2::Cpu &), squad_people(ps2::Cpu &), squad_made(ps2::Cpu &);

// The GRAPHICS page of its OPTIONS (dw4ce_empires_menu.cpp)
std::uint32_t option_pictures(ps2::Cpu &), option_letters(ps2::Cpu &), option_pictures_sent(ps2::Cpu &), option_list(ps2::Cpu &), option_frame(ps2::Cpu &), option_sprite(ps2::Cpu &);

}  // namespace dw4ce::empires
