#pragma once
// The soldiers of Samurai Warriors as squads of the player (dw4ce_swguards.cpp)

#include "dw4ce_dw5.hpp"

#include "ps2/generated.hpp"

#include <cstdint>

namespace dw4ce::swguards {

constexpr std::uint32_t kFirstStyle = 69, kFirstBody = 103, kFirstRecord = 570;  // behind those of the 19
constexpr std::uint32_t kStyleRows = 0xF780000;  // the game's table of moves, with room for more (mods/limits.txt, [kinds])

enum Man : std::uint32_t {  // who of theirs; the order of kMen in the .cpp
    infantry_sword, infantry_spear, sergeant_sword, sergeant_spear, archer, head_archer, musket, head_musket, peasant, lady_sword, lady_naginata, mistress_sword, mistress_naginata,
    spy, spy_leader, ninja, kunoichi, wild_monk, master_monk, monk_musket, master_musket, giant, sky_ninja, wind_ninja, fire_ninja, lead_archer, cannoneer, captain_sword, captain_spear,
    reserve, first_officer, first_famous = first_officer + 12, men = first_famous + 19  // twelve looks of officers without a story; Yukimura to Ina
};

// Who of them may lead a squad, in the numbers of both forces behind the 42 characters: its higher ranks, its officers without a story, its 19. What each costs, as DW4's: 1, 3 and 5 points
constexpr int kFirstLeader = 0x6A;
constexpr struct {
    const char *name;
    std::uint32_t man;
    int cost;
} kLeaders[] = {
    {"Captain (Sword)", captain_sword, 1}, {"Captain (Spear)", captain_spear, 1}, {"High Mistress", mistress_naginata, 1}, {"Master Monk", master_monk, 1}, {"Spy Leader", spy_leader, 1},
    {"Officer 1 (Sword)", first_officer, 3}, {"Officer 1 (Spear)", first_officer + 1, 3}, {"Officer 2 (Sword)", first_officer + 2, 3}, {"Officer 2 (Spear)", first_officer + 3, 3},
    {"Officer 3 (Sword)", first_officer + 4, 3}, {"Officer 3 (Spear)", first_officer + 5, 3}, {"General 1", first_officer + 6, 3}, {"General 2", first_officer + 7, 3}, {"General 3", first_officer + 8, 3},
    {"Ieyasu", first_officer + 9, 3}, {"Nagamasa", first_officer + 10, 3}, {"Kennyo", first_officer + 11, 3},
    {"Yukimura", first_famous, 5}, {"Keiji", first_famous + 1, 5}, {"Nobunaga", first_famous + 2, 5}, {"Mitsuhide", first_famous + 3, 5}, {"Goemon", first_famous + 4, 5},
    {"Kenshin", first_famous + 5, 5}, {"Oichi", first_famous + 6, 5}, {"Okuni", first_famous + 7, 5}, {"Kunoichi", first_famous + 8, 5}, {"Magoichi", first_famous + 9, 5},
    {"Shingen", first_famous + 10, 5}, {"Masamune", first_famous + 11, 5}, {"Noh", first_famous + 12, 5}, {"Hanzo", first_famous + 13, 5}, {"Ranmaru", first_famous + 14, 5},
    {"Hideyoshi", first_famous + 15, 5}, {"Yoshimoto", first_famous + 16, 5}, {"Tadakatsu", first_famous + 17, 5}, {"Ina", first_famous + 18, 5},
};
constexpr int kLeaderCount = static_cast<int>(sizeof kLeaders / sizeof kLeaders[0]);
static_assert(kFirstLeader + kLeaderCount <= 0xC0);
constexpr bool samurai(int leader) { return leader >= kFirstLeader && leader < kFirstLeader + kLeaderCount; }
constexpr bool named(int leader) { return kLeaders[leader - kFirstLeader].man >= first_officer + 9; }  // there is only one of him

bool here();                                     // the file is there and the game has the table their records stand in
void tables(bool anew), records();                      // the game's table of moves comes to its new place; all records have been read
bool file(std::uint32_t &number);
std::uint32_t record(std::uint32_t man, std::uint32_t army);  // his record, in the colours of an army (0 to 5, as force::kBlocks)
void battle();                                   // a new one is set up: nobody wears anything yet
bool is(std::uint32_t record);
bool shown(std::uint32_t &at);                   // tests: DW4_SHOW=<frame>:<every>:<man>+<man>...: one of theirs after the other, whom the player is to stand before
bool film(std::uint32_t view);                    // tests: DW4_FILM, the same list, the camera goes before each of them
std::uint32_t weapon_of_whom(ps2::Cpu &), weapon_given(ps2::Cpu &), reach_asked(ps2::Cpu &), bolt_drawn(ps2::Cpu &);  // 0x1DE1C0, 0x1CF0BC, 0x1F3214, 0x1E37F8

}
namespace dw4ce::empires {
extern const std::uint32_t kBoltOver;  // dw4ce_empires_force.cpp: places in the program of Empires stand in files of its own
}
