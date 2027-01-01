#pragma once
// Characters of Dynasty Warriors 5 and of Samurai Warriors as more officers of Xtreme Legends (dw4ce_dw5.cpp)

#include "ps2/generated.hpp"

#include <cstdint>
#include <vector>

namespace dw4ce::dw5 {

constexpr std::uint32_t kOfDw5 = 6, kOfSw1 = 19;    // Cao Pi, Pang De, Ling Tong, Guan Ping, Xing Cai, Zuo Ci; then Yukimura to Ina, in the order Samurai Warriors has them
constexpr std::uint32_t kMen = kOfDw5 + kOfSw1;
constexpr std::uint32_t kFace = 0x100 + 432;        // the number of the first portrait, behind those of dw4ce_looks.cpp
constexpr std::uint32_t kRecord = 545, kName = 342; // behind the last record; empty names behind those of all soldiers
constexpr std::uint32_t kSamuraiName = 0x184;       // theirs: behind the 36 names the game paints itself
constexpr std::uint32_t kLentName = kSamuraiName + kOfSw1, kLentNames = 5;  // and behind those what a stage of DW2 MODE lends its officers (dw4ce_dw2.cpp); the picture is full with them
constexpr std::uint32_t kSamurai = 9;               // their "kingdom"

bool on();                                          // at least one is there, and the settings want them
bool present(std::uint32_t man);                    // this one: his file is there
bool is(std::uint32_t record);                      // this record is of one of them, or the copy of it a battle has
std::uint32_t force(std::uint32_t record);          // his kingdom, as the select screen counts them
std::uint32_t gained(std::uint32_t record, bool xtreme);  // where what he has gained stands
std::uint32_t name_text(std::uint32_t name);        // 0: not one of theirs
bool speaks(std::uint32_t voice);                   // is this voice one of theirs in this battle
void voices(bool man_taken, bool woman_taken);      // a battle begins; which of the edited officers' voices are taken
std::uint32_t cries(ps2::Cpu &c, std::uint32_t voice, std::uint32_t which);
std::uint32_t line(ps2::Cpu &c, std::uint32_t number);
std::uint32_t duel_line(std::uint32_t voice);
void listed(std::uint32_t voice, const std::uint32_t (&lists)[3]);
std::uint32_t face(std::uint32_t body), eyes(std::uint32_t face);  // the number of a portrait; where the eyes are in it
const std::uint8_t *portrait(std::uint32_t face);
std::uint32_t bar_face(std::uint32_t face);
const std::vector<std::uint8_t> *painting(std::uint32_t face);
std::uint32_t row_picture();  // where the picture of the row Samurai lies, or 0
bool weapons_shown(ps2::Cpu &c);
void figure(ps2::Cpu &c, std::uint32_t record);
void wear(std::uint32_t record, std::uint32_t look);
std::uint32_t costume(std::uint32_t record);
std::uint32_t looks(std::uint32_t record);          // how many he may choose from: DW5 has two costumes in two colours, Samurai Warriors two costumes
std::uint32_t look_value(std::uint32_t record, std::uint32_t which), look_place(std::uint32_t record, std::uint32_t look);  // the game's number of one of them, and back
void paint_names(const ps2::Cpu &, std::uint32_t first, const char *one, const char *other);  // two names into the picture, `first` an even place behind kSamuraiName
std::uint32_t name_drawn(ps2::Cpu &, std::uint32_t routine), names_painted(ps2::Cpu &);  // the routines that draw a name out of the picture of all names
const char *last_name();                            // of Samurai Warriors, or null
void xtreme_kept(std::uint8_t *to), xtreme_keep(const std::uint8_t *from);  // what those of Samurai Warriors have in Xtreme Mode, kXtremeKept bytes
constexpr std::uint32_t kXtremeKept = kOfSw1 * 24;
void every_frame(), battle(), load(), save();       // what they have gained: a file beside the memory card
bool file(std::uint32_t &number);                   // the number of one of their files becomes one the game can use
std::uint32_t records_read(ps2::Cpu &), items_read(ps2::Cpu &), name_asked(ps2::Cpu &), names_loaded(ps2::Cpu &);
std::uint32_t weapons_wanted(ps2::Cpu &), weapons_came(ps2::Cpu &), weapons_go(ps2::Cpu &), weapon_given(ps2::Cpu &), weapon_of_whom(ps2::Cpu &), weapon_drawn(ps2::Cpu &), weapon_was_drawn(ps2::Cpu &), weapon_named(ps2::Cpu &), weapon_picture(ps2::Cpu &), weapon_value(ps2::Cpu &);
void test_rankings();
const std::uint8_t *narrow_name(std::uint32_t name);  // null: not one of theirs
std::uint32_t large_wanted(ps2::Cpu &), large_done(ps2::Cpu &);
const std::uint8_t *steps_of(std::uint32_t player);  // of his moves, eight bytes for each, when he plays one of Samurai Warriors (dw4ce_swmoves.cpp); nullptr else
const float *shots_of(std::uint32_t player);         // the same: twelve places for the camera, eight numbers each
std::uint32_t samurai_of(std::uint32_t player);      // which of the 19 of Samurai Warriors this player (0, 1) is in this battle; more than that: none
bool taken();                                       // a player plays one of them in this battle
std::uint32_t duel_stance(ps2::Cpu &), duel_camera(ps2::Cpu &), swing(ps2::Cpu &), common_motion(ps2::Cpu &), fingers_rest(ps2::Cpu &), element(ps2::Cpu &), thrown_read(ps2::Cpu &), thrown_from(ps2::Cpu &), thrown_drawn(ps2::Cpu &), charge_drawn(ps2::Cpu &), charge_flash(ps2::Cpu &), called_out(ps2::Cpu &), ribbon_drawn(ps2::Cpu &);

}
