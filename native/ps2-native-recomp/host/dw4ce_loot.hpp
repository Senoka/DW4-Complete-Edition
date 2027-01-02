#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ps2 {
struct Cpu;
}

// Weapons that are found, one inventory for everybody (dw4ce_loot.cpp). Xtreme Legends only
namespace dw4ce::loot {

struct Bonus { std::uint8_t kind = 0xFF, level = 0; };  // one of the game's 0 to 12, and 0 to 19
struct Weapon {
    std::uint32_t id = 0;                                       // 0: the plain one everybody has
    std::uint8_t kind = 0xFF, level = 0, extra = 0, is_new = 0;  // whose it was in the original, 0 to 10, power on top
    Bonus bonus[4];
    int worth() const;
};
static_assert(sizeof(Weapon) == 16);

// For dw4ce_gear.cpp: the same dice, and the list of what was found that is shown behind a battle
double chance();
int around(double middle, double width, int least, int most);
int hardness();
std::string bonus_name(const ps2::Cpu &, const Bonus &);
const std::vector<Weapon> &all();              // the inventory of the characters
std::uint32_t carried_by(std::uint32_t player);  // which of them he has, 0 his plain one
std::string weapon_name(const ps2::Cpu &, const Weapon &);
int weapon_power(const Weapon &);
constexpr int kNoBonus = 13, kMostExtra = 10;  // only the kinds with levels, 0 to 12, are on weapons; what comes behind them (orbs, harnesses, scrolls ...) are items of their own (the owner, 2026-12-29); how much power on top a weapon can have
int bonus_count(const Weapon &);
int place_for(const Weapon &base, const Bonus &);  // where that bonus goes: the place with its kind, or an empty one; -1: the player has to say
void put_bonus(Weapon &base, const Bonus &, int to);
std::uint32_t changes();                         // counts whenever a weapon was combined: whoever carries it may carry something else now
void changed();
void lend(std::uint32_t record, std::uint8_t kind);  // for a battle this officer fights with that kind of weapon, and with its moves; in a scene he has his own
void give_back();
using Lines = std::vector<std::array<std::string, 2>>;  // what, and how much
void note(const std::string &name, const std::string &level, int worth, bool rare, const Lines &);
void note_squad(const std::string &name, int level, bool more, std::uint32_t kills, int items);  // a squad has got on; `more`: it can carry one more item now

bool on();
std::uint32_t person(std::uint32_t number);  // who a number of the game's is, for a file; 0 nobody
void battle(const ps2::Cpu &);
bool continues(const ps2::Cpu &);  // a battle that was saved in the middle is being set up
int in_battle(std::uint32_t player, std::uint32_t kind);  // the level of the weapon he fights with, when it is of this kind; -1 without WEAPON LOOT
int level_of_own(std::uint32_t number, std::uint32_t kind);  // of somebody whose own weapon is of this kind: the level of the one he carries, or of his plain one; -1 without WEAPON LOOT
int level_shown(std::uint32_t record);           // one of the 19 on the select screen: of the weapon of his own he carries, 0 his plain one; -1 the same
std::uint32_t tenth_asked(ps2::Cpu &), eleventh_asked(ps2::Cpu &);
void middle_saved();                             // a battle is about to put together which moves it needs
void record_asked(std::uint32_t record);   // the game asks for the weapon of a record
bool changed_record(std::uint32_t record, std::uint8_t &moves, std::uint8_t &weapon, std::uint8_t &now);  // a player's: what he had in the original
bool any_changed();
bool chosen_anew();                        // since the battle was set up
void forget();                             // the main menu, or a state was loaded
void every_frame();
void falls(const ps2::Cpu &);
bool help_text(ps2::Cpu &);
void keep_stage(std::uint32_t battle, int number);           // in the same file: which map was made how hard
bool kept_stage(std::uint32_t &battle, std::uint32_t &number);
std::uint32_t learns(ps2::Cpu &), kind_asked(ps2::Cpu &), level_wanted(ps2::Cpu &), name_wanted(ps2::Cpu &), bonuses(ps2::Cpu &), defeated(ps2::Cpu &), taken(ps2::Cpu &);
std::uint32_t page_opens(ps2::Cpu &), page_input(ps2::Cpu &), page_leaves(ps2::Cpu &), page_drawn(ps2::Cpu &), panel_drawn(ps2::Cpu &), packet_sent(ps2::Cpu &), values_wanted(ps2::Cpu &), experience_page(ps2::Cpu &), found_drawn(ps2::Cpu &);

}  // namespace dw4ce::loot

// The difficulty of a map chosen by the player, in Free Mode (dw4ce_stage.cpp). Xtreme Legends only
namespace dw4ce::stage {
void forget();                             // the main menu begins
std::uint32_t box_input(ps2::Cpu &), number_asked(ps2::Cpu &), flames_drawn(ps2::Cpu &);
}

// Pieces of the game's own pages: its dark window, the blue glow behind a chosen line. `at` is room for them, for this picture
namespace dw4ce::pieces {
void put(const ps2::Cpu &, std::uint32_t at, std::uint32_t quads);
void glow(const ps2::Cpu &, std::uint32_t at, int x, int y, int w, int h, std::uint32_t strength, std::uint32_t z = 0xFFC0);
void window(const ps2::Cpu &, std::uint32_t at, int x, int y, int w, int h, std::uint32_t z = 0xFFC0);  // 0x800 bytes
int width_of(const std::string &);
}
