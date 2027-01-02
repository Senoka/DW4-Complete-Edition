#pragma once

#include "dw4ce_loot.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Weapons, items and levels of the player's squads (dw4ce_gear.cpp): in Xtreme Legends with BODYGUARD FORCE and WEAPON LOOT both on, in Empires with BODYGUARD FORCE (the levels alone)
namespace dw4ce::gear {

enum Family : std::uint8_t { sword, spear, pike, bow, crossbow, bombs, engine, charm, families };
constexpr std::uint8_t kFirstKind = 44;          // a weapon of theirs is a loot::Weapon of the kind 44 + family: 44 to 46 are the game's own for soldiers
constexpr int kUnits = 14, kMostLevel = 20, kKillsForLevel = 100, kPlaces = 5;

struct Item {
    std::uint8_t kind = 0xFF, level = 0;         // one of the game's 0 to 12, and 0 to 19
};
constexpr int kItemKinds = 13;
struct Kit {  // what a type of squad has, for each character by himself
    std::uint32_t kills = 0, arm = 0;
    std::array<std::uint8_t, kPlaces> item{};    // which kinds, one more than its number, 0 none. Of what level is the same for everybody: the best that was found
    std::uint8_t left[3] = {};
    int level() const { return kills / kKillsForLevel + 1 < kMostLevel ? static_cast<int>(kills / kKillsForLevel) + 1 : kMostLevel; }
    int places() const { return 1 + level() / 5; }
};

bool on();
Family family_of(int unit);
const char *family_name(Family);
bool useful(int unit, int kind);                 // is this item of any use to these soldiers?
Kit kit(std::uint32_t who, int unit);
void wear(std::uint32_t who, int unit, const Kit &);  // and the weapon is taken from whichever other squad of his has it
const std::vector<loot::Weapon> &arms();
int best(int kind);                              // the level of the best one that was found, -1 none: as with the items of the characters there is one of each
bool is_new(int kind);
const loot::Weapon *arm(std::uint32_t id);
void seen(std::uint32_t id);
void seen_item(int kind);
std::string name(const ps2::Cpu &, const loot::Weapon &);
// The picture of a weapon, 144 x 96 dots, one for all five where the soldiers have only one. True: the game has to fetch it from the disc first (0x152F90 with the
// player, `kind` and `tier`)
constexpr std::uint32_t kNoPicture = 0xFFFF;
std::uint32_t picture_of(std::uint8_t kind, std::uint8_t level);
bool picture_wanted(const ps2::Cpu &, std::uint32_t player, std::uint32_t picture, std::uint32_t &kind, std::uint32_t &tier);
bool picture_there(std::uint32_t player, std::uint32_t picture);
int amount(int kind, int level);                 // how much an item of that level gives
std::string effect(int kind, int level);

bool carried(std::uint32_t id);                  // by any squad of anybody
loot::Weapon joined(const loot::Weapon &base, const loot::Weapon &fed, int from, int to);  // what they become: a bonus goes over, or if there is none the iron
void join(const ps2::Cpu &, std::uint32_t base, std::uint32_t fed, int from, int to);
void discard(const ps2::Cpu &, std::uint32_t id);
int power(const loot::Weapon &);
loot::Weapon roll_arm(double luck, bool famous);
Item roll_item(const ps2::Cpu &, double luck);
void take(const ps2::Cpu &, loot::Weapon, const char *how);
void take(const ps2::Cpu &, Item, const char *how);

// The battle: which squads there are, in the order of the force's own list
void undress();
int by_level(std::uint32_t squad, int of);  // what its level adds to that
void allow_items(bool);  // some stages have none (dw4ce_force.cpp)
int dress(std::uint32_t squad, std::uint32_t who, int unit, bool manual);  // says how much life its items give. manual: the player wears the Bodyguard Manual, which also counts without WEAPON LOOT
void lead(std::uint32_t squad, std::uint32_t record, const loot::Weapon &);  // who leads it has a weapon of the characters, with all its power
void first_picture();                            // the squads have been made
double luck();                                   // of all squads that are there, for what officers leave
void models_wanted(const ps2::Cpu &);            // those of the weapons the squads carry are loaded with the battle's
void battle_over();              // written down, and whoever has got on is told on the page of the results
void forget();
void give(const ps2::Cpu &, std::uint32_t who);
// What the hooks of both games tell: somebody was hit by somebody and may have fallen; out of sight v0 is how much one squad hurts another, and so many of the other fell
void met(std::uint32_t by, std::uint32_t whom, bool fell), far_met(ps2::Cpu &, std::uint32_t attacker, std::uint32_t other), far_fell(std::uint32_t squad, std::uint32_t many);
std::uint32_t created(ps2::Cpu &), worked_out(ps2::Cpu &), struck(ps2::Cpu &), far_blow(ps2::Cpu &), far_beaten(ps2::Cpu &), far_leader(ps2::Cpu &);

}  // namespace dw4ce::gear
