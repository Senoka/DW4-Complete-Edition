#pragma once
// Officers of Samurai Warriors who lead a squad with somebody else's weapon (dw4ce_swlead.cpp)

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::swlead {

constexpr std::uint32_t kFirstStyle = 120;                 // the moves of the 19 for leaders, one row for each, behind those of dw4ce_swguards.cpp in its table
constexpr std::uint32_t kFirstRecord = 700, kRecords = 12;  // behind those of dw4ce_swguards.cpp
constexpr std::uint32_t kFirstBody = 160, kBodies = 13;    // the officers without a weapon in their hands

bool can(std::uint32_t man);                               // one of swguards::Man: there is a body of his without a weapon
std::uint32_t record(std::uint32_t place, std::uint32_t like, std::uint32_t man);  // that man with that body: a copy of this record for the n-th leader of this battle (0 to 11)
bool is(std::uint32_t body);                               // one of these bodies
void records(), battle();                                  // all records have been read; a battle is set up
bool file(std::uint32_t &number);
std::uint32_t reach_asked(ps2::Cpu &), like_a_character(ps2::Cpu &);  // 0x1F3214; 0x2DB2F4, 0x2DB50C

}
