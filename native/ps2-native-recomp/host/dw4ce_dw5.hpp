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
constexpr std::uint32_t kEmpiresRecord = 281;       // Empires: they are the officers from here on (dw4ce_empires_samurai.cpp)
constexpr std::uint32_t kFirstBody = 84, kFirstKind = 56;  // the number of their first body and of their first kind of weapon
constexpr std::uint32_t kSlots = 2 + kOfSw1;        // whose moves go by their own rules: the two players, and in Empires each of the 19 whom the computer plays
constexpr std::uint32_t kFirstMovesInEmpires = 69;   // their rows in Empires' table of moves (kFirstStyle of dw4ce_dw5.cpp)
constexpr std::uint32_t kOfEmpires = 0xFEC6000, kOfEmpiresSize = 0x3A000;  // the last part of own::kGuests. In XL it is for those who lead a squad with a weapon of theirs
constexpr std::uint32_t kLeadFiles = kOfEmpires + 0x31000, kLeadFilesSize = 0x800;  // (dw4ce_swlead.cpp)

bool on();                                          // at least one is there, and the settings want them
bool present(std::uint32_t man);                    // this one: his file is there
bool is(std::uint32_t record);                      // this record is of one of them, or the copy of it a battle has
bool samurai(std::uint32_t record);                 // the same, and of Samurai Warriors
bool samurai_kind(std::uint32_t kind);              // a kind of weapon of one of the 19 who are there
bool ours(std::uint32_t block);                     // this model in somebody's hand is one of ours (XL)
std::uint32_t force(std::uint32_t record);          // his kingdom, as the select screen counts them
std::uint32_t gained(std::uint32_t record, bool xtreme);  // where what he has gained stands
std::uint32_t name_text(std::uint32_t name);        // 0: not one of theirs
bool speaks(std::uint32_t voice);                   // is this voice one of theirs in this battle
void voices(bool man_taken, bool woman_taken);      // a battle begins; which of the edited officers' voices are taken
std::uint32_t cries(ps2::Cpu &c, std::uint32_t voice, std::uint32_t which);
std::uint32_t line(ps2::Cpu &c, std::uint32_t number);
std::uint32_t duel_line(std::uint32_t voice);
bool sentence(std::uint32_t samurai, std::uint32_t n, std::uint32_t at);  // Empires: line n of one of the 19 (0 to 18) to this place
std::uint32_t spoken(ps2::Cpu &c, std::uint32_t number), cries_of(ps2::Cpu &c, std::uint32_t samurai, std::uint32_t part);
void listed(std::uint32_t voice, const std::uint32_t (&lists)[3]);
std::uint32_t face(std::uint32_t body), eyes(std::uint32_t face);  // the number of a portrait; where the eyes are in it
const std::uint8_t *portrait(std::uint32_t face);
std::uint32_t bar_face(std::uint32_t face);
std::uint32_t painting_from(std::uint32_t samurai);  // the sector at which the large painting of one of the 19 begins
const std::vector<std::uint8_t> *painting(std::uint32_t face);
void scene_rows(bool scene);  // the game's own two rows of moves are its own while a scene runs
std::uint32_t in_scene(ps2::Cpu &c, std::uint32_t routine, std::uint32_t person, std::uint32_t record);  // but not for himself
std::uint32_t row_picture();  // where the picture of the row Samurai lies, or 0
bool weapons_shown(ps2::Cpu &c);
void figure(ps2::Cpu &c, std::uint32_t record);
void wear(std::uint32_t record, std::uint32_t look);
// Xtreme Legends: somebody of this game with the weapon of one of the 19, in the menus (the created officers)
std::uint32_t moves_in_menu(std::uint32_t kind);                       // their moves stand in the row of the table this returns
void figure_armed(ps2::Cpu &c, std::uint32_t kind, int level);        // the select screen: the figure is about to be loaded (level -1: as he has fought)
void weapon_now(ps2::Cpu &c, std::uint32_t kind, std::uint32_t level), weapon_gone(ps2::Cpu &c);  // the officer editor: what is loaded goes, this one is there at once
std::uint32_t picture_from(std::uint32_t kind, std::uint32_t tier);   // the sector at which the small picture of such a weapon begins (8 of them)
bool second_look(std::uint32_t look);                  // whether a number for the look of the 19 (Empires counts six: three bodies in two colours) is their second costume
std::uint32_t swing_of(std::uint32_t body, std::uint32_t look);  // Empires: where the row is for how his hair and clothes swing, 0: it is none of the 19
void figure_of(ps2::Cpu &c, std::uint32_t k);          // Empires: he is about to be shown on a page of a campaign, and nobody else is there
std::uint32_t costume(std::uint32_t record);
std::uint32_t looks(std::uint32_t record);          // how many he may choose from: DW5 has two costumes in two colours, Samurai Warriors two costumes
std::uint32_t look_value(std::uint32_t record, std::uint32_t which), look_place(std::uint32_t record, std::uint32_t look);  // the game's number of one of them, and back
void paint_names(const ps2::Cpu &, std::uint32_t first, const char *one, const char *other);  // two names into the picture, `first` an even place behind kSamuraiName
std::uint32_t name_drawn(ps2::Cpu &, std::uint32_t routine, std::uint32_t two = 0), names_painted(ps2::Cpu &);  // the routines that draw a name out of the picture of all names
const char *last_name();                            // of Samurai Warriors, or null
void xtreme_kept(std::uint8_t *to), xtreme_keep(const std::uint8_t *from);  // what those of Samurai Warriors have in Xtreme Mode, kXtremeKept bytes
constexpr std::uint32_t kXtremeKept = kOfSw1 * 24;
void every_frame(), battle(), load(), save();       // what they have gained: a file beside the memory card
bool file(std::uint32_t &number);                   // the number of one of their files becomes one the game can use
std::uint32_t file_now(std::uint32_t number);       // one of their files straight into the memory (0: it is none, or there is no room)
std::uint32_t records_read(ps2::Cpu &), items_read(ps2::Cpu &), name_asked(ps2::Cpu &), names_loaded(ps2::Cpu &);
std::uint32_t weapons_wanted(ps2::Cpu &), weapons_came(ps2::Cpu &), weapons_go(ps2::Cpu &), weapon_given(ps2::Cpu &), weapon_of_whom(ps2::Cpu &), weapon_drawn(ps2::Cpu &), weapon_was_drawn(ps2::Cpu &), weapon_named(ps2::Cpu &), weapon_picture(ps2::Cpu &), weapon_value(ps2::Cpu &);
void test_rankings();
const std::uint8_t *narrow_name_of(std::uint32_t samurai);  // the same for one of the 19
const std::uint8_t *narrow_name(std::uint32_t name);  // null: not one of theirs
std::uint32_t large_wanted(ps2::Cpu &), large_done(ps2::Cpu &);
const std::uint8_t *steps_of(std::uint32_t slot);   // of his moves, eight bytes for each, when he plays one of Samurai Warriors (dw4ce_swmoves.cpp); nullptr else
void lead(std::uint32_t record, std::uint32_t squad, std::uint32_t kind, std::uint32_t level);  // XL: in this battle the officer with this record leads this squad with a weapon of theirs
std::uint32_t leads();                              // how many do
void no_leads();                                    // a battle is set up. (Not in battle(): with UNIQUE OFFICERS on that runs once more behind the leaders, and they stood there without a weapon)
std::uint32_t slots();                              // as many slots may have somebody
std::uint32_t body_of_moves(std::uint32_t person);  // Xtreme Legends: who carries a weapon of one of Dynasty Warriors 5 or Samurai Warriors has the moves of this body; 0: nobody's
std::uint32_t person_in(std::uint32_t slot);         // his number on the field; ~0: he is not there
std::uint32_t slot_of(std::uint32_t person);        // whose rules those of somebody in the battle are (where he stands in the memory)
std::uint32_t carried_by(std::uint32_t record);      // Empires: whose weapon of the 19 the officer with this record has (0 to 18, kOfSw1: none of theirs): each of them his own, a created officer whom he has chosen
void weapon_in_editor(ps2::Cpu &c, std::uint32_t k);  // Empires' officer editor: the weapon of one of them (0 to 18) is there at once; the one before goes with the next, its last picture may still be drawn
constexpr std::uint32_t kOfEditor = 0xFC00, kOfEditorSize = 0x200;  // behind kOfEmpires: what that editor needs (dw4ce_empires_editor.cpp, the last quarter of it dw4ce_dw5.cpp)
void arm(std::uint32_t record, std::uint32_t k);     // Empires: this record gets the moves and the weapon of one of them (those of a created officer)
std::uint32_t record_in_slot(std::uint32_t slot);    // Empires: the record of whoever fights with that weapon and is not played
std::uint32_t samurai_in(std::uint32_t place);      // which of the 19 has this place in the battle: in XL the two players', in Empires each who fights there
std::uint32_t place_of_body(std::uint32_t body);
bool thrown_of(std::uint32_t what, std::uint32_t &place, std::uint32_t &which);  // whose this is that flies, by its number, and his how many-th
std::uint32_t records_in_empires(ps2::Cpu &);
std::uint32_t made_after(std::uint32_t which);      // the character of DW4 this one of the 19 is made after
void scene_weapons(ps2::Cpu &);                     // Empires: the weapons of those in a scene of the story
void cast(ps2::Cpu &, const std::vector<std::uint32_t> &others);  // Empires: who of them is in the battle that is set up
const float *shots_of(std::uint32_t player);         // the same: twelve places for the camera, eight numbers each
std::uint32_t samurai_of(std::uint32_t slot);        // which of the 19 of Samurai Warriors this player (0, 1) is in this battle, or whoever has this slot; more than that: none
std::uint32_t first_player();                        // the number the first player has as a person of the battle
bool taken();                                       // a player plays one of them in this battle
std::uint32_t duel_stance(ps2::Cpu &), duel_camera(ps2::Cpu &), scene_hands(ps2::Cpu &), swing(ps2::Cpu &), common_motion(ps2::Cpu &), fingers_rest(ps2::Cpu &), element(ps2::Cpu &), thrown_read(ps2::Cpu &), thrown_from(ps2::Cpu &), thrown_drawn(ps2::Cpu &), charge_drawn(ps2::Cpu &), charge_flash(ps2::Cpu &), called_out(ps2::Cpu &), ribbon_drawn(ps2::Cpu &);

}
