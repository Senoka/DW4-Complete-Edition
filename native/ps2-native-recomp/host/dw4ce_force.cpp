// BODYGUARD FORCE (SETTINGS; what is different in Empires stands in dw4ce_empires_force.cpp): the player leads a force of several squads in place of the bodyguards.
//
// The game's bodyguards are one squad with a record of its own: eight people, eight names, eight bits. A force cannot live in it. Its units are ordinary
// squads instead: a battle is set up from a table of squads and one of plans (who leads, who follows, how many, how strong), and here rows of ours are put
// behind the game's (0x13E490). From then on the game does all of it: bodies, moves, weapons, the way over the map, the fights, the saved battle.
//
//   the rows     0x13E490  the tables are copied to memory of ours, with a row for each unit; the row of the bodyguards is marked as not there
//   the orders   0x160938  the button for the bodyguards goes through the same three as before (byte 0x46EEC7): march, follow, hold
//   the bars     0x19AB00  green ones without a name
//   the page     0x24ECC0  SET BODYGUARDS: which soldiers a unit has, and which officer leads it
//
// How many units somebody has, and which, goes by his rank (0x13D170, 0 to 16) and by what the player has done. The choice is kept in a file beside the
// memory card (<card>.force). docs/05c_BODYGUARD_FORCE.md is the study this was made from.
#include "dw4ce_force.hpp"
#include "dw4ce_force_where.hpp"
#include "dw4ce_swguards.hpp"
#include "dw4ce_swlead.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_gear.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_loot.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace dw4ce::force {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u;

constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerCopy = 0x198, kPlayerNumber = 0x19A, kThere = 0x3626CC;
constexpr std::uint32_t kRecords = 0x362678, kRecordCount = 0x36267C, kRecordSize = 24;
constexpr std::uint32_t kPlanCount = 0x362698, kPlans = 0x3626A0, kRowCount = 0x3626A8, kSquads = 0x3626B0;
constexpr std::uint32_t kStage = 0x46ECF6, kMode = 0x46ECFA, kStory = 4, kOrder = 0x46EEC7;
constexpr std::uint32_t kMine = own::kForce.at, kMyPlans = kMine + 0x1400, kText = kMine + 0x3000;
// What SET BODYGUARDS draws: every letter takes 144 bytes, a full list of leaders 54 KB. It lies where the life bars have theirs, there are none before a battle. (Up to 1.29.1 it had 24 KB behind kText
// and ran on into what DW2 MODE keeps.) The question has the last part of the room
constexpr std::uint32_t kPagePackets = own::kBars.at, kPageRoom = 0x20000, kPageQuestion = 0x18000;
static_assert(kPagePackets + 2 * kPageRoom <= own::kBars.end);
constexpr std::uint32_t kFlags = 0x5C, kState = 0x53, kPeople = 0x50, kPlace = 0x10;
constexpr std::uint32_t kNotThere = 0xFF;
constexpr int kSlots = 6;

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }

// ---------------------------------------------------------------- the soldiers

enum Deed : std::uint32_t { none = 0, turbans = 1, nanman = 2, amazons = 4, sun = 8, yue = 16 };  // what has to have been done
struct Unit {
    const char *name;
    int leader, soldier;  // from 1000 on: from the block of the army's colour; from 3000 on: one of Samurai Warriors'
    int kind, life, rank;
    std::uint32_t deed;
    const char *how;      // for the deeds
};
constexpr Unit kUnits[] = {
    {"Swordsmen", 1004, 1000, 1, 200, 0, none, ""},
    {"Spearmen", 1005, 1001, 1, 200, 1, none, ""},
    {"Archers", 1012, 1011, 2, 200, 2, none, ""},
    {"Pikemen", 1006, 1002, 1, 210, 4, none, ""},
    {"Crossbowmen", 1014, 1013, 3, 200, 6, none, ""},
    {"Bombadiers", 1003, 1003, 1, 220, 8, none, ""},
    {"Imperial Guards", 1009, 1007, 1, 240, 10, none, ""},
    {"Elite Pikemen", 1010, 1008, 1, 250, 12, none, ""},
    {"Lady Guards", 2001, 2000, 1, 230, 0, sun, "Raise Sun Shang Xiang to Rank 8."},
    {"Yellow Turbans", 465, 462, 1, 200, 0, turbans, "Win a battle in which\nYellow Turbans fight."},
    {"Sorcerers", 529, 528, 1, 230, 4, turbans, "Win a battle in which\nYellow Turbans fight. Rank 12."},
    {"Nanman Warriors", 482, 481, 1, 220, 0, nanman, "Win a battle in which\nthe Nanman fight."},
    {"Amazons", 493, 494, 1, 220, 0, amazons, "Win a battle in which\nAmazons fight."},
    {"Juggernaut", 312, 312, 7, 400, 0, yue, "Raise Yue Ying\nto the highest rank."},
    // Those of Samurai Warriors, with its disc only (dw4ce_swguards.cpp), by how strong they are there: attack and defence together, and the skill
    {"Ashigaru (Sword)", 3000 + swguards::sergeant_sword, 3000 + swguards::infantry_sword, 1, 200, 0, none, ""},
    {"Ashigaru (Spear)", 3000 + swguards::sergeant_spear, 3000 + swguards::infantry_spear, 1, 200, 1, none, ""},
    {"Ashigaru Archers", 3000 + swguards::head_archer, 3000 + swguards::archer, 2, 200, 2, none, ""},
    {"Peasants", 3000 + swguards::peasant, 3000 + swguards::peasant, 1, 180, 0, none, ""},
    {"Musketeers", 3000 + swguards::head_musket, 3000 + swguards::musket, 3, 200, 5, none, ""},
    {"Ladies (Sword)", 3000 + swguards::mistress_sword, 3000 + swguards::lady_sword, 1, 210, 3, none, ""},
    {"Ladies (Naginata)", 3000 + swguards::mistress_naginata, 3000 + swguards::lady_naginata, 1, 220, 5, none, ""},
    {"Warrior Monks", 3000 + swguards::master_monk, 3000 + swguards::wild_monk, 1, 220, 4, none, ""},
    {"Monks (Musket)", 3000 + swguards::master_musket, 3000 + swguards::monk_musket, 3, 220, 7, none, ""},
    {"Spies", 3000 + swguards::spy_leader, 3000 + swguards::spy, 1, 200, 6, none, ""},
    {"Clan Ninjas", 3000 + swguards::spy_leader, 3000 + swguards::ninja, 1, 220, 8, none, ""},
    {"Kunoichi", 3000 + swguards::kunoichi, 3000 + swguards::kunoichi, 1, 220, 8, none, ""},
    {"Reserve Guard", 3000 + swguards::captain_spear, 3000 + swguards::reserve, 1, 230, 9, none, ""},
    {"Sky Ninjas", 3000 + swguards::sky_ninja, 3000 + swguards::sky_ninja, 1, 230, 10, none, ""},
    {"Fire Ninjas", 3000 + swguards::fire_ninja, 3000 + swguards::fire_ninja, 1, 230, 11, none, ""},
    {"Wind Ninjas", 3000 + swguards::wind_ninja, 3000 + swguards::wind_ninja, 1, 250, 12, none, ""},
    {"Castle Archers", 3000 + swguards::lead_archer, 3000 + swguards::lead_archer, 2, 240, 13, none, ""},
    {"Cannoneers", 3000 + swguards::cannoneer, 3000 + swguards::cannoneer, 3, 240, 14, none, ""},
    {"Strike Ninjas", 3000 + swguards::giant, 3000 + swguards::giant, 1, 600, 15, none, ""},
};
constexpr int kOfDw4 = 14;
constexpr int kUnitCount = static_cast<int>(std::size(kUnits));
constexpr int kBlocks[6] = {321, 346, 371, 396, 418, 440};      // Wei, Wu, Shu, three of the others
constexpr int kLadies[6] = {342, 367, 392, 496, 498, 496};

constexpr int kSlotRank[kSlots] = {0, 2, 5, 8, 12, 16};         // from which rank on somebody has so many units
// Who may lead them goes by points: 1 at first, 10 at the highest rank
constexpr int points_at(int rank) { return 1 + rank * 9 / 16; }

// Who leads a unit: 0 one of its own, 1 and 2 one of those who lead the ordinary squads of a battle, 3 to 8 an officer with one of the bodies the unnamed ones have, from kFamous on one of the 42 characters
constexpr int kBodies = 8, kFamous = 0x40, kCharacters = 42;
constexpr struct {
    const char *name;
    std::uint8_t body, weapon;  // of the record: +4 the body (+3 is the face), +0x15 what he holds: 0x2C sword, 0x2D spear, 0x2E halberd
} kOfficers[kBodies] = {{"Major (Sword)", 0x33, 0x2C}, {"Major (Spear)", 0x33, 0x2D}, {"Strategist", 0x2E, 0x2C}, {"Vanguard (Sword)", 0x2C, 0x2C}, {"Vanguard (Spear)", 0x2C, 0x2D}, {"Vanguard (Halberd)", 0x2C, 0x2E}, {"Sub General (Sword)", 0x2D, 0x2C}, {"Sub General (Spear)", 0x2D, 0x2D}};
constexpr std::uint32_t kMajor = 0x129;  // the name in a record; the armies have theirs from 321 to 454
// What a leader costs: a major 1 (up to the ninth 1.22 the first two were sub generals; the owner wants ordinary leaders at the start, 2026-12-29), another officer without a name 3, one of the 42 characters 5
// Those of Samurai Warriors, with its disc (dw4ce_swguards.hpp)
constexpr int kSamurai = swguards::kFirstLeader;
static_assert(kSamurai == kFamous + kCharacters);
using swguards::kLeaders, swguards::samurai;
constexpr bool once_only(int officer) { return samurai(officer) ? swguards::named(officer) : officer >= kFamous; }  // somebody with a name
constexpr int cost_of(int officer) { return samurai(officer) ? kLeaders[officer - kSamurai].cost : !officer ? 0 : officer >= kFamous ? 5 : officer <= 2 ? 1 : 3; }
static_assert(kUnitCount == gear::kUnits);
// their forces, as officers::force counts them: Wei, Wu, Shu, Dong Zhuo's, Lu Bu's, Yuan Shao's, the Yellow Turbans, the Nanman
constexpr char kForces[kCharacters + 1] = "222000111420412113522000112600011227711012";

struct Slot {
    std::uint8_t unit = 0xFF, officer = 0, dye = 0, left = 0;  // dye, of the first row alone: the colour of them all, 0 that of the army
    std::uint32_t arm = 0;  // the officer's weapon, one of the characters' inventory; 0 his own
};
using Force = std::array<Slot, kSlots>;

struct Taken {  // what a battle was set up with
    std::uint32_t on = 0;  // 1, and 2 and 4: the first and the second player had the manual
    std::array<Force, 2> force{};
    bool manual(std::uint32_t player) const { return on >> (1 + player) & 1; }
};
Taken g_taken, g_middle;  // of the battle that runs, and of the one that was saved in the middle
std::map<std::uint32_t, Force> g_forces;  // by who he is (loot::person)
std::uint32_t g_deeds = 0;
std::string g_file;

std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".force"; }
struct Header {
    char mark[4] = {'D', 'W', '4', 'F'};
    std::uint32_t version = 2, people = 0, deeds = 0;
    Taken middle;
};

void load() {
    if (g_file == path() && !g_file.empty()) return;
    g_file = path(), g_forces.clear(), g_deeds = 0;
    std::FILE *f = g_file.empty() ? nullptr : (files::settle(), os::open(g_file, "rb"));
    if (!f) return;
    Header h;
    if (std::fread(&h, sizeof h, 1, f) == 1 && !std::memcmp(h.mark, "DW4F", 4) && h.version == 2 && h.people <= 10000) {
        g_deeds = h.deeds, g_middle = h.middle;
        for (std::uint32_t i = 0; i < h.people; ++i) {
            std::uint32_t who;
            Force force;
            if (std::fread(&who, sizeof who, 1, f) != 1 || std::fread(force.data(), sizeof(Slot), kSlots, f) != kSlots) break;
            g_forces[who] = force;
        }
    }
    std::fclose(f);
}
void save() {
    if (path().empty()) return;
    Header h;
    h.people = static_cast<std::uint32_t>(g_forces.size()), h.deeds = g_deeds, h.middle = g_middle;
    std::vector<std::uint8_t> file(sizeof h);
    std::memcpy(file.data(), &h, sizeof h);
    for (const auto &[who, force] : g_forces) {
        const std::size_t at = file.size();
        file.resize(at + 4 + sizeof(Slot) * kSlots);
        std::memcpy(file.data() + at, &who, 4), std::memcpy(file.data() + at + 4, force.data(), sizeof(Slot) * kSlots);
    }
    files::keep(path(), std::move(file));
}

// ---------------------------------------------------------------- who may have what

std::uint32_t player_at(std::uint32_t player) { return kPlayers + player * kPlayerSize; }
std::uint32_t number_of(std::uint32_t player) { return ld8(player_at(player) + kPlayerNumber); }
bool there(std::uint32_t player) { return ld32(where().there) >> player & 1; }

int rank_of(const Cpu &c, std::uint32_t number) {
    static const char *fixed = std::getenv("DW4_FORCE_RANK");  // tests
    if (fixed) return std::atoi(fixed);
    Guest g(c);
    g.arg(0, number);
    return std::clamp<int>(static_cast<int>(g.call(0x13D170)), 0, 16);
}
std::uint32_t deeds(const Cpu &c) {
    load();
    static const char *all = std::getenv("DW4_FORCE_DEEDS");
    if (all) return 0xFF;
    std::uint32_t d = g_deeds;
    if (rank_of(c, 13) >= 8) d |= sun;
    if (rank_of(c, 41) >= 16) d |= yue;
    return d;
}
bool there_is(int unit) { return unit < kOfDw4 || swguards::here(); }
bool may_have(int unit, int rank, std::uint32_t done) { return there_is(unit) && rank >= kUnits[unit].rank && (!kUnits[unit].deed || done & kUnits[unit].deed); }
int slots(int rank) { return static_cast<int>(std::count_if(std::begin(kSlotRank), std::end(kSlotRank), [&](int r) { return rank >= r; })); }

std::uint32_t name_of_record(std::uint32_t record) { return ld16(ld32(kRecords) + record * kRecordSize); }
// Whose people somebody is, as in kForces
int side_of(std::uint32_t player) {
    const std::uint32_t number = number_of(player);
    if (number < kCharacters) return kForces[number] - '0';
    return static_cast<int>(officers::force(ld16(player_at(player) + 0x196)));
}
std::uint32_t units_made();
// Is the character in this battle, on whichever side, now or later? Then he is no bodyguard in a story
bool in_battle(std::uint32_t character) {
    for (std::uint32_t side = 0; side < 2; ++side) {
        std::uint32_t n = ld32(kPlanCount + side * 4);
        if (ld32(kPlans + side * 4) == kMyPlans) n -= std::min<std::uint32_t>(n, units_made());  // the units already made do not count
        for (std::uint32_t i = 0; i < n; ++i)
            if (const std::uint32_t record = ld16(ld32(kPlans + side * 4) + i * 12 + 2); record < kCharacters + 0u && record == character) return true;
    }
    return false;
}
bool may_lead(std::uint32_t player, int officer) {
    if (officer <= kBodies) return true;
    if (samurai(officer)) {
        if (!swguards::here()) return false;
        const std::uint32_t man = kLeaders[officer - kSamurai].man;
        for (std::uint32_t p = 0; p < 2 && man >= swguards::first_famous; ++p)  // not beside himself
            if (there(p) && ld32(kRecords) && ld8(ld32(kRecords) + ld16(player_at(p) + kPlayerCopy) * kRecordSize + 4) == dw5::kFirstBody + man - swguards::first_famous) return false;  // (who he is, not whose weapon he fights with)
        return true;
    }
    const std::uint32_t character = static_cast<std::uint32_t>(officer - kFamous);
    if (character >= kCharacters) return false;
    for (std::uint32_t p = 0; p < 2; ++p)
        if (there(p) && number_of(p) == character) return false;
    return ld8(kMode) != kStory || (kForces[character] - '0' == side_of(player) && !in_battle(character));
}

// What he takes along: his choice as far as he may have it. Whoever never chose has swordsmen, and one more unit of them for each place
Force force_of(const Cpu &c, std::uint32_t player) {
    load();
    const int rank = rank_of(c, number_of(player)), room = slots(rank);
    static const char *test = std::getenv("DW4_FORCE_TEST");  // <unit>:<officer>,...
    if (test) {
        Force f;
        const char *at = test;
        for (Slot &s : f) {
            int unit = 0, officer = 0, used = 0;
            if (std::sscanf(at, "%d:%d%n", &unit, &officer, &used) < 2) break;
            s.unit = static_cast<std::uint8_t>(unit), s.officer = static_cast<std::uint8_t>(officer), at += used;
            if (*at++ != ',') break;
        }
        return f;
    }
    const std::uint32_t done = deeds(c);
    Force f;
    if (const auto it = g_forces.find(loot::person(number_of(player))); it != g_forces.end()) f = it->second;
    int points = points_at(rank);
    for (int i = 0; i < kSlots; ++i) {
        Slot &s = f[static_cast<std::size_t>(i)];
        if (i >= room) {
            s = {};
            continue;
        }
        if (s.unit >= kUnitCount || !may_have(s.unit, rank, done)) s.unit = 0;
        if (cost_of(s.officer) > points || !may_lead(player, s.officer)) s.officer = 0;
        if (!s.officer) s.arm = 0;
        for (int k = 0; k < i; ++k)
            if (once_only(s.officer) && f[static_cast<std::size_t>(k)].officer == s.officer) s.officer = 0;
        points -= cost_of(s.officer);
    }
    return f;
}

// ---------------------------------------------------------------- the battle

struct Mine {
    std::uint32_t squad = 0;  // in the battle
    std::uint32_t who = 0;    // whose it is: the player's officer, as in g_forces
    std::uint8_t player = 0, row = 0;
    int unit = 0;
    std::uint32_t leader = 0xFFFF;  // the record of the officer who was chosen to lead it
    int order = -1;           // the last one that was given
    float x = 0, z = 0;       // where it is to go or stay
    bool runs = false;        // it was called back
    float was_x = 0, was_z = 0;  // where it stood when it last got on, and how long ago
    int still = 0, again = 0;
    std::uint32_t asked = 0, asked_from = 0, asked_who = 0;  // for the log: how often the game asked where he goes, and from where
    bool beside = false;      // following and near: it stands here, not on top of the player
    float beside_x = 0, beside_z = 0;
};
std::vector<Mine> g_mine;
// What the squads carried when the battle was set up
using Carried = std::array<gear::Kit, 2 * kSlots>;
Carried g_carried;
std::uint32_t g_changes = 0;  // how often weapons had been combined when the battle was set up
Carried carried_now(const std::array<Force, 2> &force) {
    Carried all{};
    for (std::uint32_t p = 0; p < 2; ++p)
        for (std::size_t i = 0; i < kSlots; ++i)
            if (there(p) && force[p][i].unit < kUnitCount && gear::on()) all[p * kSlots + i] = gear::kit(loot::person(number_of(p)), force[p][i].unit), all[p * kSlots + i].kills = 0;
    return all;
}
std::uint32_t units_made() { return static_cast<std::uint32_t>(g_mine.size()); }

// The weapon an officer leads a squad with: one that is there, and that the player does not carry himself
bool may_carry(int officer) { return officer && (!samurai(officer) || swlead::can(kLeaders[officer - kSamurai].man)); }  // (of those of Samurai Warriors his own is a part of his body, so there has to be one without it)
const loot::Weapon *lent_to(std::uint32_t player, const Slot &s, std::size_t which) {
    static const char *test = std::getenv("DW4_LEAD");  // <kind>:<level from 0 on>, for tests: every officer who leads a squad has that; or several with commas, one for each squad, the kind 99: none
    static std::array<loot::Weapon, 2 * kSlots> many;
    const auto held = [](const char *text) {
        loot::Weapon w;
        int kind = 0, level = 8;
        if (std::sscanf(text, "%d:%d", &kind, &level) >= 1) w.id = 0xFFFFFFFF, w.kind = static_cast<std::uint8_t>(kind), w.level = static_cast<std::uint8_t>(level), w.extra = 2, w.bonus[0] = {0, 9}, w.bonus[1] = {2, 9};
        return w;
    };
    if (!may_carry(s.officer) || !gear::on()) return nullptr;
    if (test) {
        const char *at = test;
        for (std::size_t i = 0; i < which && std::strchr(at, ','); ++i) at = std::strchr(at, ',') + 1;
        many[which] = held(at);
        return many[which].kind < 99 ? &many[which] : nullptr;
    }
    if (!s.arm || s.arm == loot::carried_by(player)) return nullptr;
    if (s.officer >= kFamous && in_battle(static_cast<std::uint32_t>(s.officer - kFamous))) return nullptr;  // he fights in this battle himself: both have one record
    for (const loot::Weapon &w : loot::all())
        if (w.id == s.arm) return &w;
    return nullptr;
}
int g_again = 0;
// What the players have equipped (harness, orb, items; 0x29 none): the page of the briefing writes it into the battle's own records only (0x146870), and setting a battle up fills those from
// what the character had before (0x146318), so the choice was lost the second time (up to 1.23.1, reported by a player)
constexpr std::uint32_t kEquipped = 0x46E675, kPlayerRecordSize = 0x1E2, kEquippedPlaces = 8;
std::array<std::uint8_t, 2 * kEquippedPlaces> g_equipped{};
template <class F> void each_equipped(F &&f) {
    for (std::uint32_t p = 0; p < 2; ++p)
        for (std::uint32_t i = 0; i < kEquippedPlaces; ++i) f(kEquipped + p * kPlayerRecordSize + i, g_equipped[p * kEquippedPlaces + i]);
}
// The game's Bodyguard Manual, one of the items a player wears. In the original it teaches the first bodyguards, and those are not there with a force. So it strengthens the squads: a fifth more
// life, attack and defence, and where a squad has its highest level everybody in it fights as only its officer does without it (the owner, 2027-01-01)
constexpr std::uint8_t kManual = 26;
bool has_manual(std::uint32_t player) {
    static const bool test = std::getenv("DW4_MANUAL") != nullptr;  // for tests: he has it
    bool has = test;
    each_equipped([&](std::uint32_t at, std::uint8_t kept) { has = has || (at >= kEquipped + player * kPlayerRecordSize && at < kEquipped + player * kPlayerRecordSize + kEquippedPlaces && (g_again ? kept : ld8(at)) == kManual); });
    return has;
}
struct Leader {
    std::uint32_t record;
    loot::Weapon weapon;
    std::uint32_t squad;
};
std::vector<Leader> g_leaders;  // officers who fight with another kind of weapon in this battle
std::uint32_t squad_place(std::uint32_t row) { return here().squads + row * 0x68; }  // side 0

// The colour of the player's army: that of its first ordinary soldiers
// Of his own side: the rows of the battle are those of side 0. (Up to the eighth 1.22 it was the first ordinary soldier of either side, and the infantry of the Yellow Turbans was not known:
// with them his men were purple.)
int colour(std::uint32_t plans, std::uint32_t count, std::uint32_t rows) {
    int votes[6] = {};
    for (std::uint32_t i = 0; i < rows; ++i) {
        const std::uint32_t plan = ld8(kMine + i * 16);
        if (plan >= count) continue;
        const std::uint32_t soldier = ld16(plans + plan * 12 + 4);
        if (soldier >= 462 && soldier <= 469) ++votes[5];
        for (int k = 0; k < 6; ++k)
            if (soldier >= static_cast<std::uint32_t>(kBlocks[k]) && soldier < static_cast<std::uint32_t>(kBlocks[k]) + 15) ++votes[k];
    }
    if (const int *best = std::max_element(std::begin(votes), std::end(votes)); *best) return static_cast<int>(best - votes);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t soldier = ld16(plans + i * 12 + 4), type = ld8(plans + i * 12 + 7);
        if (type != 6 && type != 7) continue;
        for (int k = 5; k >= 0; --k)
            if (soldier >= static_cast<std::uint32_t>(kBlocks[k]) && soldier < static_cast<std::uint32_t>(kBlocks[k]) + 15) return k;
    }
    return 3;
}
std::uint32_t record_for(int which, int army) {
    if (which >= 3000) return swguards::record(static_cast<std::uint32_t>(which - 3000), static_cast<std::uint32_t>(army));
    return static_cast<std::uint32_t>(which >= 2000 ? kLadies[army] + which - 2000 : which >= 1000 ? kBlocks[army] + which - 1000 : which);
}
// An officer nobody knows with that body and weapon, who does not fight here himself, best in the colours of the army; else he wears them for this battle
struct Dyed {
    std::uint32_t record;
    std::uint8_t colour;
};
std::vector<Dyed> g_dyed;
void undye() {
    if (ld32(kRecordCount) > 300)
        for (const Dyed &d : g_dyed) st8(ld32(kRecords) + d.record * kRecordSize + 5, d.colour);
    g_dyed.clear();
}
std::uint32_t officer_record(int which, int army) {
    const auto &o = kOfficers[which - 1];
    std::uint32_t best = 0;
    int least = 100;
    const bool major = o.body == 0x33;
    for (std::uint32_t r = major ? 321 : kCharacters; r < (major ? 455u : 300u); ++r) {
        const std::uint32_t at = ld32(kRecords) + r * kRecordSize;
        if (ld8(at + 4) != o.body || ld8(at + 0x15) != o.weapon || (major && ld16(at) != kMajor)) continue;
        if (std::any_of(g_dyed.begin(), g_dyed.end(), [&](const Dyed &d) { return d.record == r; })) continue;
        int bad = ld8(at + 5) == static_cast<std::uint32_t>(army) ? 0 : 1;
        for (std::uint32_t side = 0; side < 2 && bad < 100; ++side)
            for (std::uint32_t i = 0; i < ld32(kPlanCount + side * 4); ++i)
                if (ld16(ld32(kPlans + side * 4) + i * 12 + 2) == r) bad += 5;
        if (bad < least) least = bad, best = r;
    }
    if (best) {
        const std::uint32_t at = ld32(kRecords) + best * kRecordSize + 5;
        g_dyed.push_back({best, static_cast<std::uint8_t>(ld8(at))});
        if (least < 5) st8(at, static_cast<std::uint8_t>(army));
    }
    return best;
}

// How strong an ordinary squad of this battle is: the middle one of those of both sides that no officer leads, its life and its level (plan + 0 and + 9). All the rest the game works out by itself, for ours as for
// everybody: flames of the map and DIFFICULTY come on top of these two (0x15C330, 0x15C100, 0x15BD70)
struct Usual {
    int life = 200, level = 0;
};
Usual usual() {
    std::vector<int> life, level;
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0; i < ld32(kPlanCount + side * 4); ++i) {
            const std::uint32_t at = ld32(kPlans + side * 4) + i * 12, kind = ld8(at + 8);
            if (const std::uint32_t of = ld8(at + 7); (of == 6 || of == 7) && kind >= 1 && kind <= 5 && ld16(at + 2) >= 300) life.push_back(static_cast<int>(ld16(at))), level.push_back(static_cast<int>(ld8(at + 9)));
        }
    if (static const bool say = std::getenv("DW4_GEAR_LOG") != nullptr; say) {
        std::fprintf(stderr, "[usual] life");
        for (int v : life) std::fprintf(stderr, " %d", v);
        std::fprintf(stderr, " level");
        for (int v : level) std::fprintf(stderr, " %d", v);
        std::fprintf(stderr, "\n");
    }
    if (life.size() < 3) return {};
    std::sort(life.begin(), life.end()), std::sort(level.begin(), level.end());
    return {std::clamp(life[life.size() / 2], 150, 300), level[level.size() / 2]};
}

// Two rules of some stages of the LEGEND and CHALLENGE MODE (0x61 to 0x8A), asked of the game itself: no bodyguards (0x2E18F0), no items (0x2E1940; the weapon and what it has stays)
bool stage_says(const Cpu &c, std::uint32_t what) {
    Guest g(c);
    g.arg(0, ld8(kStage));
    return g.call(what) != 0;
}
constexpr std::uint32_t kNoGuards = 0x2E18F0, kNoItems = 0x2E1940;
bool never_here(const Cpu &c) {  // versus, challenge and Xtreme Mode have none of this, and the stages without bodyguards
    const std::uint32_t mode = ld8(kMode);
    return mode == 6 || mode == 7 || mode == 0x11 || stage_says(c, kNoGuards);
}
bool stage_has_guards() {
    const std::uint32_t mode = ld8(kMode), n = ld32(kRowCount);
    if (mode == 6 || mode == 7 || mode == 0x11 || n < 8 || n > 235) return false;
    // the two rows of the bodyguards: the one of a player who is there has a plan of class 5
    for (std::uint32_t p = 0; p < 2; ++p)
        if (const std::uint32_t k = ld8(ld32(kSquads) + (n - 3 + p) * 16); k != kNotThere && k < ld32(kPlanCount) && ld8(ld32(kPlans) + k * 12 + 7) == 5) return true;
    return false;
}
int player_row(std::uint32_t player, std::uint32_t n) {  // his row in the table: class 0, there, his record
    const std::uint32_t record = ld16(player_at(player) + kPlayerCopy);
    for (std::uint32_t i = n - 7; i < n - 3; ++i)
        if (const std::uint32_t k = ld8(ld32(kSquads) + i * 16); k != kNotThere && ld8(ld32(kPlans) + k * 12 + 7) == 0 && ld16(ld32(kPlans) + k * 12 + 2) == record) return static_cast<int>(i);
    // now and then he begins in the place of a squad of the stage: the row of his bodyguards says whose they are
    const std::uint32_t guards = ld32(kSquads) + (n - 3 + player) * 16, i = ld8(guards + 13);
    if (ld8(guards) == kNotThere || i >= n - 7) return -1;
    if (const std::uint32_t k = ld8(ld32(kSquads) + i * 16); k == kNotThere || ld16(ld32(kPlans) + k * 12 + 2) != record) return -1;
    std::fprintf(stderr, "[force] player %u begins in the place of squad %u\n", player + 1, i);
    return static_cast<int>(i);
}

// Is it one of ours? From the squad of a character, or -1
int mine_of(std::uint32_t squad) {
    for (std::size_t i = 0; i < g_mine.size(); ++i)
        if (g_mine[i].squad == squad) return static_cast<int>(i);
    return -1;
}

constexpr int kFollow = 0, kMarch = 1;  // the order of the bodyguards: the shield, the sword; 2 the hand, hold
void give(const Cpu &c, Mine &m, int order, std::uint32_t players) {
    Guest g(c);
    const std::uint32_t s = m.squad;
    const auto call = [&](std::uint32_t f, std::uint32_t a, std::uint32_t b) { g.arg(0, a), g.arg(1, b), g.call(f); };
    st32(s + kFlags, ld32(s + kFlags) & ~0xC0u);
    m.runs = false;
    if (order == kFollow) {
        call(where().state_given, s, 3), call(where().step, s, 0), call(where().goes_along, s, 1), call(where().target_now, s, players), call(where().target_given, s, players);
        return;
    }
    call(where().state_given, s, 2), call(where().step, s, 0);
    g.argf(0, m.x), g.argf(1, m.z), g.arg(0, s), g.call(where().to_point);
}
bool can_stand(const Cpu &c, float x, float z) {
    if (x < 0 || z < 0 || x > 155000 || z > 155000) return false;
    Guest g(c);
    st32(g.scratch, std::bit_cast<std::uint32_t>(x)), st32(g.scratch + 4, std::bit_cast<std::uint32_t>(z));
    g.arg(0, g.scratch);
    return g.call(where().can_stand) != 0;
}

// Is a wall between two places? (what the game's own soldiers ask before they go for somebody)
bool in_the_way(const Cpu &c, float x, float z, float to_x, float to_z) {
    Guest g(c);
    for (std::uint32_t i = 0; i < 8; ++i) st32(g.scratch + 4 * i, 0);
    const std::pair<std::uint32_t, float> places[] = {{0, x}, {8, z}, {16, to_x}, {24, to_z}};
    for (const auto &[at, v] : places) st32(g.scratch + at, std::bit_cast<std::uint32_t>(v));
    g.arg(0, g.scratch), g.arg(1, g.scratch + 16);
    return g.call(where().in_the_way) != 0;
}

// How many cells of 5,000 the way of the game's soldiers has from one place to another (0x167900 says which cell is next), -1 there is none
int way(const Cpu &c, float x, float z, float to_x, float to_z) {
    Guest g(c);
    const auto cell = [](float v) { return static_cast<std::uint8_t>(v / 5000); };
    std::uint8_t cx = cell(x), cz = cell(z);
    const std::uint8_t gx = cell(to_x), gz = cell(to_z);
    for (int n = 0; n < 40; ++n) {
        if (cx == gx && cz == gz) return n;
        st8(g.scratch, cx), st8(g.scratch + 1, cz), st8(g.scratch + 4, gx), st8(g.scratch + 5, gz);
        g.arg(0, g.scratch), g.arg(1, g.scratch + 4), g.arg(2, g.scratch + 8), g.call(where().next_cell);
        const std::uint8_t nx = static_cast<std::uint8_t>(ld8(g.scratch + 8)), nz = static_cast<std::uint8_t>(ld8(g.scratch + 9));
        if (nx == cx && nz == cz) return -1;
        cx = nx, cz = nz;
    }
    return -1;
}
// March: that way, as far as there is ground they can get to without going far round
void march(const Cpu &c, Mine &m, float sx, float sz) {
    const float fx = m.x, fz = m.z, from_x = ldf(m.squad + kPlace), from_z = ldf(m.squad + kPlace + 4);
    for (float far = 60000; far >= 500; far -= 500) {
        const float x = fx + sx * far, z = fz + sz * far;
        if (!can_stand(c, x, z)) continue;
        const int n = way(c, from_x, from_z, x, z);
        if (n < 0 || n > static_cast<int>(far / 5000 * 1.6f) + 2) continue;
        m.x = x, m.z = z;
        return;
    }
}

}  // namespace

namespace {
constexpr Where kXlWhere{
    .state_given = 0x163490, .step = 0x15A910, .goes_along = 0x15A330, .target_now = 0x15A500, .target_given = 0x15A4E0, .to_point = 0x162FE0, .players_squad = 0x2194E0, .can_stand = 0x1666B0, .in_the_way = 0x133E00,
    .next_cell = 0x167900, .walks_to = 0x16C230, .does = 0x16C320, .lies = 0x16BF60, .place = 0x16C280, .cell_of = 0x16C1F0, .seen = 0x164F20, .enemy_near = 0x205A40, .looks_round = 0x203FB0,
    .large_cell = 0x16C200, .small_cell = 0x16C1E0, .duel_between = 0x222940, .duel_thought = 0x222B70, .able_now = 0, .duel_able = 0x3205E0, .there = kThere, .order = kOrder, .may_enter = 1,
    .archers = ENTER(0x16F4C8),
};
}  // namespace
const Where &where() { return running() == Game::Empires ? kEmpiresWhere : kXlWhere; }

bool on() { return running() == Game::Xl && complete_edition() && settings().force; }

// 0x13E490, once for a battle: the tables are complete, nothing has been made from them yet
std::uint32_t rows_ready(Cpu &c) {
    g_mine.clear(), g_taken = {}, undye(), swguards::battle(), swlead::battle(), gear::undress(), loot::give_back(), g_leaders.clear();
    if (running() != Game::Xl || !complete_edition()) return 0;
    load();
    const bool continued = loot::continues(c);
    if (!(continued ? g_middle.on : on()) || !stage_has_guards() || (!continued && stage_says(c, kNoGuards))) {
        if (on()) std::fprintf(stderr, "[force] no squads here: mode %u, stage %u%s\n", ld8(kMode), ld8(kStage), stage_says(c, kNoGuards) ? ", the stage has no bodyguards" : "");
        return 0;
    }
    gear::allow_items(!stage_says(c, kNoItems));
    g_taken.on = 1;
    const std::uint32_t n = ld32(kRowCount), plans = ld32(kPlanCount);
    if (plans > 200 || !ld32(kRecordCount)) return 0;
    for (std::uint32_t i = 0; i < n * 16; i += 4) st32(kMine + i, ld32(ld32(kSquads) + i));
    for (std::uint32_t i = 0; i < plans * 12; i += 4) st32(kMyPlans + i, ld32(ld32(kPlans) + i));
    const int his_army = colour(kMyPlans, plans, n);
    const Usual ordinary = usual();
    std::fprintf(stderr, "[force] an ordinary squad of this battle: life %d, level %d; difficulty %u, flames %u\n", ordinary.life, ordinary.level, ld8(0x46ECFB) & 3u, ld8(0x46ECF9));
    std::uint32_t row = n, plan = plans;
    for (std::uint32_t p = 0; p < 2; ++p) {
        if (!there(p)) continue;
        const int his = player_row(p, n);
        if (his < 0) {
            std::fprintf(stderr, "[force] player %u has no row in this battle\n", p + 1);
            static const bool tables = std::getenv("DW4_FORCE_TABLE") != nullptr;
            for (std::uint32_t i = n - 8; tables && i < n; ++i) {
                const std::uint32_t q = ld32(kSquads) + i * 16, k = ld8(q), d = ld32(kPlans) + k * 12;
                std::fprintf(stderr, "[force]   row %u of %u: plan %u, place %u, captain %u", i, n, k, ld8(q + 10), ld8(q + 13));
                if (k != kNotThere) std::fprintf(stderr, ", record %u, class %u", ld16(d + 2), ld8(d + 7));
                std::fprintf(stderr, " (his record %u)\n", ld16(player_at(p) + kPlayerCopy));
            }
            continue;
        }
        st8(kMine + (n - 3 + p) * 16, kNotThere);
        Force force = continued ? g_middle.force[p] : force_of(c, p);
        for (Slot &s : force)
            if (s.unit < kUnitCount && !there_is(s.unit)) s.unit = 0;  // saved with the disc of Samurai Warriors, continued without it
        g_taken.force[p] = force;
        const bool manual = continued ? g_middle.manual(p) : !stage_says(c, kNoItems) && has_manual(p);
        if (manual) g_taken.on |= 2u << p, std::fprintf(stderr, "[force] player %u has the Bodyguard Manual\n", p + 1);
        const int army = force[0].dye && force[0].dye <= 6 ? force[0].dye - 1 : his_army;  // the colour he has chosen, or that of his army
        int k = 0;
        for (const Slot &s : force) {
            if (s.unit >= kUnitCount) continue;
            const Unit &u = kUnits[s.unit];
            std::uint32_t leader = record_for(u.leader, army);
            if (samurai(s.officer)) leader = swguards::here() ? swguards::record(kLeaders[s.officer - kSamurai].man, static_cast<std::uint32_t>(army)) : leader;
            else if (s.officer >= kFamous) leader = static_cast<std::uint32_t>(s.officer - kFamous);
            else if (s.officer) {
                if (const std::uint32_t r = officer_record(s.officer, army)) leader = r;
            }
            const std::uint32_t q = kMine + row * 16, d = kMyPlans + plan * 12, his_row = kMine + static_cast<std::uint32_t>(his) * 16;
            for (std::uint32_t i = 0; i < 16; i += 4) st32(q + i, ld32(his_row + i));
            st8(q, static_cast<std::uint8_t>(plan));
            for (std::uint32_t i = 6; i < 10; ++i) st8(q + i, 0);
            st8(q + 10, static_cast<std::uint8_t>(his)), st8(q + 13, static_cast<std::uint8_t>(his)), st8(q + 11, 3), st8(q + 12, 0), st8(q + 14, 0x40);
            // as strong as everybody else in this battle (the owner, 2026-12-29; before it went by the player's rank), what one kind of soldiers has more than another is the game's own. Every
            // level of theirs gives 3 in 100 on top, then what they carry
            const int extra = gear::dress(squad_place(row), loot::person(number_of(p)), s.unit, manual), plain = ordinary.life + u.life - 200;
            const int life = plain + gear::by_level(squad_place(row), plain + 10 * static_cast<int>((ld8(0x46ECFB) & 3) + ld8(0x46ECF9))) + extra;
            if (const loot::Weapon *w = lent_to(p, s, g_mine.size())) {
                if (samurai(s.officer)) leader = swlead::record(static_cast<std::uint32_t>(g_mine.size()), leader, kLeaders[s.officer - kSamurai].man);
                if (std::none_of(g_leaders.begin(), g_leaders.end(), [&](const Leader &l) { return l.record == leader; })) gear::lead(squad_place(row), leader, *w), g_leaders.push_back({leader, *w, squad_place(row)});
            }
            // machines: one, two or three with the squad size. An officer who leads them comes on top
            // The giants of Samurai Warriors: three, six or nine (the owner, 2027-01-01)
            const int by_size = settings().squad >= 20 ? 3 : settings().squad >= 10 ? 2 : 1;
            static const bool alone = std::getenv("DW4_LEAD_ALONE") != nullptr;  // for tests: nobody is with him
            const int people = alone ? 1 : u.soldier == 3000 + static_cast<int>(swguards::giant) ? 3 * by_size : u.kind != 7 ? 5 : (settings().squad >= 20 ? 3 : settings().squad >= 10 ? 2 : 1) + (s.officer ? 1 : 0);
            st16(d, static_cast<std::uint16_t>(life)), st16(d + 2, static_cast<std::uint16_t>(leader)), st16(d + 4, static_cast<std::uint16_t>(record_for(u.soldier, army)));
            st8(d + 6, static_cast<std::uint8_t>(people)), st8(d + 7, 6), st8(d + 8, static_cast<std::uint8_t>(u.kind)), st8(d + 9, static_cast<std::uint8_t>(ordinary.level)), st8(d + 10, 0), st8(d + 11, 0);
            Mine m;
            m.player = static_cast<std::uint8_t>(p), m.row = static_cast<std::uint8_t>(row), m.squad = squad_place(row), m.unit = s.unit, m.who = loot::person(number_of(p));
            if (s.officer) m.leader = leader;
            g_mine.push_back(m);
            std::fprintf(stderr, "[force] %llu: player %u, unit %d: %s (record %u under %u), squad %u of the army in colour %d, life %d\n", static_cast<unsigned long long>(frame_count()), p + 1, ++k, u.name, record_for(u.soldier, army), leader, row, army, life);
            ++row, ++plan;
        }
    }
    if (g_mine.empty()) return 0;
    // The same character of DW4 may lead a squad of each player: both have one record, and so one kind of weapon: the first that was lent
    for (const Mine &m : g_mine)
        if (const auto first = std::find_if(g_leaders.begin(), g_leaders.end(), [&](const Leader &l) { return l.record == m.leader; }); first != g_leaders.end() && std::none_of(g_leaders.begin(), g_leaders.end(), [&](const Leader &l) { return l.squad == m.squad; })) {
            const Leader his{m.leader, first->weapon, m.squad};
            gear::lead(m.squad, m.leader, his.weapon), g_leaders.push_back(his);
        }
    g_carried = carried_now(g_taken.force), g_changes = loot::changes();
    st32(kSquads, kMine), st32(kPlans, kMyPlans), st32(kRowCount, row), st32(kPlanCount, plan);
    return 0;
}

namespace {
bool chosen_anew(const Cpu &c) {
    if (!on() || !g_taken.on) return false;
    for (std::uint32_t p = 0; p < 2; ++p) {
        if (!there(p)) continue;
        const Force now = force_of(c, p);
        if (std::memcmp(now.data(), g_taken.force[p].data(), sizeof(Slot) * kSlots)) return true;
        if (g_taken.manual(p) != (!stage_says(c, kNoItems) && has_manual(p))) return true;
    }
    if (g_changes != loot::changes()) return true;
    const Carried now = carried_now(g_taken.force);
    for (std::size_t i = 0; i < now.size(); ++i)
        if (now[i].arm != g_carried[i].arm || now[i].item != g_carried[i].item) return true;
    return false;
}
}  // namespace

// 0x14D650, v0 how the briefing has ended, 0 START. The battle was set up before it. If a weapon or a unit was chosen since then it is set up once more, the
// way the game does that itself after CHANGE CHARACTER, all of it: while the briefing opens the game begins to load the motions, bodies and weapons of the battle
// that was set up (0x12C460). So first it has to stop that (0x130310, 0x1301F0) and give it back (0x12C4C0), then 0x147FD0 clears the battle away and 0x147710
// makes it, s1 the mode, and then it is loaded. (The first 1.22 left the loading out: empty hands, the moves of before, bodies out of shape, no display.)
std::uint32_t briefing_over(Cpu &c) {
    if (g_again == 0) {
        // a battle that is continued has its state from the card and nothing can be chosen: setting it up anew would lose all that was fought
        if (c.r[2].d[0] == 0 && loot::continues(c)) return 0;
        if (c.r[2].d[0] != 0 || (!loot::chosen_anew() && !chosen_anew(c))) return 0;
        std::fprintf(stderr, "[force] something was chosen in the briefing: the battle is set up again\n");
        each_equipped([](std::uint32_t at, std::uint8_t &kept) { kept = ld8(at); });
    }
    const std::uint32_t back = ENTER(0x14D650);
    switch (g_again++) {
    case 0: return set(c.r[31], back), ENTER(0x130310);
    case 1: return set(c.r[4], 0), set(c.r[31], back), ENTER(0x1301F0);
    case 2: return set(c.r[31], back), ENTER(0x12C4C0);
    case 3: return set(c.r[31], back), ENTER(0x147FD0);
    case 4: return set(c.r[4], c.r[17].w[0]), set(c.r[31], back), ENTER(0x147710);
    case 5: each_equipped([](std::uint32_t at, std::uint8_t &kept) { st8(at, kept); }); return set(c.r[31], back), ENTER(0x12C460);
    default: g_again = 0, set(c.r[2], 0); return 0;
    }
}

// 0x147710, a battle is about to be set up. Where the players begin is thrown with dice (0x140DC0), and the map of the briefing shows it: the second time has to
// throw the same
std::uint32_t set_up(Cpu &) {
    static std::uint32_t seed[2] = {};
    const std::uint32_t at = ld32(0x2FFFA8) + 0xA8;
    if (static const bool memory = std::getenv("DW4_SETUP_MEMORY") != nullptr; memory) std::fprintf(stderr, "[memory] %llu: a battle is set up, %u bytes free, %u pieces in the reserve\n", static_cast<unsigned long long>(frame_count()), ld32(0x36CD40), reserve::pieces());
    static const char *test = std::getenv("DW4_SETUP_SEED");
    if (test && !g_again) st32(at, static_cast<std::uint32_t>(std::strtoul(test, nullptr, 0))), st32(at + 4, static_cast<std::uint32_t>(std::strtoul(test, nullptr, 0)) * 2654435761u);
    for (std::uint32_t i = 0; i < 2; ++i) g_again ? st32(at + i * 4, seed[i]) : void(seed[i] = ld32(at + i * 4));
    return 0;
}

// Where the units stand that follow: around the player at some distance, each at the side it comes from, apart from one another, and not right behind him, where the
// camera looks from. (All of them walked up to him at first: thirty people stood on top of him.)
void around(const Cpu &c, std::uint32_t p, float x, float z, float way) {
    constexpr float kPi = 3.14159265f, kNear = 520, kApart = 0.85f, kBehind = 0.75f;
    const auto turned = [](float a) { return std::remainder(a, 2 * kPi); };
    std::vector<Mine *> all;
    std::vector<float> at;
    for (Mine &m : g_mine) {
        m.beside = false;
        const float dx = ldf(m.squad + kPlace) - x, dz = ldf(m.squad + kPlace + 4) - z;
        if (m.player != p || m.order != kFollow || !ld8(m.squad + kPeople) || std::hypot(dx, dz) > 2500) continue;
        at.push_back(std::hypot(dx, dz) < 60 ? way + static_cast<float>(all.size()) - 2.5f : std::atan2(dx, dz)), all.push_back(&m);
    }
    for (int round = 0; round < 12; ++round)
        for (std::size_t i = 0; i < all.size(); ++i) {
            for (std::size_t k = 0; k < i; ++k)
                if (const float d = turned(at[i] - at[k]); std::fabs(d) < kApart) {
                    const float by = (kApart - std::fabs(d)) / 2 * (d < 0 ? -1.0f : 1.0f);
                    at[i] += by, at[k] -= by;
                }
            if (const float d = turned(at[i] - way - kPi); std::fabs(d) < kBehind) at[i] += (kBehind - std::fabs(d)) * (d < 0 ? -1.0f : 1.0f);
        }
    // Ground is not enough: in a gorge the nearest place lay behind the rock, they ran against it and stood beside the player, in front of the camera (Empires, 2027-01-01). So there is no wall between
    // him and the place, else the next one to the left or right is tried, then one further out. Two do not share a place
    std::vector<std::pair<float, float>> taken;
    const auto free = [&](float a, float r) {
        const float to_x = x + std::sin(a) * r, to_z = z + std::cos(a) * r;
        return std::fabs(turned(a - way - kPi)) > kBehind - 0.15f && std::none_of(taken.begin(), taken.end(), [&](const auto &t) { return std::hypot(t.first - to_x, t.second - to_z) < 250; }) &&
               can_stand(c, to_x, to_z) && !in_the_way(c, x, z, to_x, to_z);
    };
    for (std::size_t i = 0; i < all.size(); ++i) {
        Mine &m = *all[i];
        float far = 0;
        for (const float r : {kNear, kNear + 280, kNear + 560})
            for (int step = 0; step < 15 && far == 0; ++step)
                if (const float a = at[i] + static_cast<float>((step + 1) / 2) * (step & 1 ? 0.35f : -0.35f); free(a, r)) at[i] = a, far = r;
        for (float r = far > 0 ? far : kNear; r > 150; r -= 120) {
            const float to_x = x + std::sin(at[i]) * r, to_z = z + std::cos(at[i]) * r;
            if (far == 0 && !can_stand(c, to_x, to_z)) continue;
            taken.emplace_back(to_x, to_z);
            // a few steps of the player do not set all of them going
            if (std::hypot(to_x - m.beside_x, to_z - m.beside_z) > 200 || std::hypot(m.beside_x - x, m.beside_z - z) < 350) m.beside_x = to_x, m.beside_z = to_z;
            m.beside = true;
            break;
        }
        if (static const bool log = std::getenv("DW4_FORCE_LOG") != nullptr; log && frame_count() % 304 < 8) {
            const float sx = ldf(m.squad + kPlace), sz = ldf(m.squad + kPlace + 4);
            std::uint32_t does = 99, lx = 0, lz = 0;
            for (std::uint32_t k = 0; k < people() && does == 99; ++k)
                if (const std::uint32_t q = m.asked_who ? m.asked_who : member_record(k); ld32(q) == m.squad) {
                    Guest g(c);
                    g.arg(0, q), does = g.call(where().does), lx = ld32(character(ld8_wide(q + 9))), lz = ld32(character(ld8_wide(q + 9)) + 8);
                }
            const float px = std::bit_cast<float>(lx), pz = std::bit_cast<float>(lz);
            std::fprintf(stderr, "[beside] %llu squad %u: ring %.0f, %.0f %.0f; from the player %d, from the squad %d, from its first man (%.0f %.0f) %d; he does %u; asked %u times, last from %X; walks to %.0f %.0f, marks %08X %08X, person %u\n", static_cast<unsigned long long>(frame_count()), m.row,
                         static_cast<double>(far), static_cast<double>(m.beside_x), static_cast<double>(m.beside_z), in_the_way(c, x, z, m.beside_x, m.beside_z), in_the_way(c, sx, sz, m.beside_x, m.beside_z),
                         static_cast<double>(px), static_cast<double>(pz), in_the_way(c, px, pz, m.beside_x, m.beside_z), does, m.asked, m.asked_from, static_cast<double>(ldf(m.asked_who + 0x1C)), static_cast<double>(ldf(m.asked_who + 0x20)), m.asked_who ? ld32(m.asked_who + 0x24) : 0,
                         m.asked_who ? ld32(m.asked_who + 0x28) : 0, m.asked_who ? ld8_wide(m.asked_who + 9) : 0);
        }
    }
}

// 0x2055C0, a0 who leads a squad, a1 the squad: where he goes
std::uint32_t leader_goes(Cpu &c) {
    if (g_mine.empty()) return 0;
    const int i = mine_of(c.r[5].w[0]);
    if (i < 0) return 0;
    Mine &m = g_mine[static_cast<std::size_t>(i)];
    ++m.asked, m.asked_from = c.r[31].w[0], m.asked_who = c.r[4].w[0];
    if (!m.beside) return 0;
    Guest g(c);
    st32(g.scratch, std::bit_cast<std::uint32_t>(m.beside_x)), st32(g.scratch + 4, std::bit_cast<std::uint32_t>(m.beside_z));
    g.arg(0, c.r[4].w[0]), g.arg(1, g.scratch), g.call(where().walks_to);
    return c.r[31].w[0] | kReturn;
}

// 0x15A1A0 (Empires 0x156E90), a0 a squad: does it go right up to its place? Who follows a squad of his own side on the same piece of land is there for the game once he is within 600 of it. Our places are
// 520 away from the player: whoever began beside him, as all do in Empires, had arrived before he went, and thirty people stood around the player in front of the camera (2027-01-01). Asked where he
// walks only (four places); the mark itself means more than that
std::uint32_t right_up_to_it(Cpu &c) {
    if (g_mine.empty()) return 0;
    const std::uint32_t from = c.r[31].w[0];
    if (from != 0x206230 && from != 0x2065C0 && from != 0x2069F8 && from != 0x206CC8 && from != 0x202B10 && from != 0x202EA0 && from != 0x2035D8 && from != 0x2038C8) return 0;
    const int i = mine_of(c.r[4].w[0]);
    if (i < 0 || !g_mine[static_cast<std::size_t>(i)].beside) return 0;
    const Mine &m = g_mine[static_cast<std::size_t>(i)];
    if (std::hypot(ldf(m.squad + kPlace) - m.beside_x, ldf(m.squad + kPlace + 4) - m.beside_z) < 150) return 0;  // near enough, he need not push his way through the others
    set(c.r[2], 1);
    return c.r[31].w[0] | kReturn;
}

// The record of an officer says his moves and his weapon. It is changed where those of the players are, behind the hook that puts all records right (unique::battle)
void leaders_armed() {
    loot::give_back(), dw5::no_leads();
    for (const Leader &l : g_leaders) {
        loot::lend(l.record, l.weapon.kind);
        if (dw5::samurai_kind(l.weapon.kind)) dw5::lead(l.record, l.squad, l.weapon.kind, l.weapon.level);
    }
}
// Tests. DW4_SHOW_LEAD=<frame>:<every>:<n>+<n>...: the player is to stand before the officer of his n-th squad (from 0 on), one after the other. And what the officers of all squads do: DW4_LEAD_LOG=1
std::map<std::uint32_t, int> g_blows, g_felled;  // by the number of who strikes
bool leader_shown(std::uint32_t &at) {
    static const char *spec = std::getenv("DW4_SHOW_LEAD");
    static const bool log = std::getenv("DW4_LEAD_LOG") != nullptr;
    if ((!spec && !log) || g_mine.empty()) return false;
    std::vector<std::uint32_t> who(g_mine.size(), ~0u);
    for (std::uint32_t i = 1; i < people(); ++i)
        for (std::size_t n = 0; n < g_mine.size(); ++n)
            if (ld32(character(i) + 0x19C) == g_mine[n].leader && ld8(character(i) + 0x1AE) != 0xFF && ld32(member_record(i)) == g_mine[n].squad && static_cast<std::int16_t>(ld16(character(i) + 0x1DE)) > 0) who[n] = i;
    struct Did { std::uint32_t move = 0; std::map<std::uint32_t, int> begun; };
    static std::vector<Did> did;
    did.resize(std::max(did.size(), who.size()));
    for (std::size_t n = 0; log && n < who.size(); ++n)
        if (who[n] != ~0u)
            if (const std::uint32_t m = ld16(character(who[n]) + 0x40); m != did[n].move) ++did[n].begun[did[n].move = m];
    if (log && frame_count() % 600 == 0)
        for (std::size_t n = 0; n < who.size(); ++n) {
            std::fprintf(stderr, "[lead] %llu: squad %zu, record %u, person %d, life %d, %d blows hit, %d fell:", static_cast<unsigned long long>(frame_count()), n, g_mine[n].leader, static_cast<int>(who[n]), who[n] == ~0u ? 0 : ld16(character(who[n]) + 0x1DE) / 16, g_blows[who[n]], g_felled[who[n]]);
            for (const auto &[m, times] : did[n].begun) if (m >= 150) std::fprintf(stderr, " %u x%d", m, times);
            std::fprintf(stderr, "\n");
        }
    unsigned long long from = 0;
    unsigned every = 0;
    int used = 0;
    if (!spec || std::sscanf(spec, "%llu:%u:%n", &from, &every, &used) < 2 || frame_count() < from || !every || (frame_count() - from) % every > 1) return false;
    std::vector<unsigned> list;
    for (const char *t = spec + used; *t; ++t) {
        char *end = nullptr;
        list.push_back(static_cast<unsigned>(std::strtoul(t, &end, 10)));
        if (!*(t = end)) break;
    }
    const std::size_t n = list.empty() ? 0 : list[(frame_count() - from) / every % list.size()];
    return n < who.size() && who[n] != ~0u && (at = character(who[n]), true);
}
bool lent(std::uint32_t id) {
    load();
    return id && std::any_of(g_forces.begin(), g_forces.end(), [&](const auto &p) { return std::any_of(p.second.begin(), p.second.end(), [&](const Slot &s) { return s.arm == id; }); });
}

// 0x160938, once in eight pictures: what the units are to do
// How well the computer fights hangs on one number of each person, 0 to 19 (+0x39 of the member, 0x16C1B0; tables 0x31AC74, 0x5C a step): how often he parries, evades, how
// long his rows of blows are and how long he waits. The game takes it from who he is and from the difficulty. Our soldiers go on from there: with every level of their squad a
// little further, at level 20 they have the best there is (the owner, 2026-12-29). Those who lead them learn the same way, and at level 20 they fight as the enemy in a duel does:
// with the duel's table of what one is able to (0x3205E0, not 0x320590), and awake in every picture instead of in every eighth (0x222940, what the duel does between two thoughts)
namespace {
constexpr std::uint32_t kSkill = 0x39, kBest = 19;
struct Taught {
    bool known = false, duels = false, leads = false;  // duels: 1 what one is able to there, 2 also the quick thoughts in between, 3 all of it
    std::uint8_t own = 0, now = 0;
};
std::vector<Taught> g_taught;
std::uint32_t g_states[32] = {}, g_unseen = 0;  // for the log: what they were doing between two thoughts
std::uint32_t g_hits = 0, g_falls = 0, g_got = 0, g_lost = 0, g_life[512] = {};  // for the log: blows of the leaders that hit, who fell by them, blows they got and life they lost
std::uint32_t g_all_hits = 0, g_all_falls = 0, g_all_got = 0, g_all_lost = 0, g_at_officers = 0, g_from_officers = 0, g_in_reach = 0, g_officer_in_reach = 0;  // (and how many thoughts they had with an enemy in reach, with an officer) the same of everybody else in the squads: blows that hit, who fell by them, blows they got, who of them fell
std::uint32_t g_thinks = 0, g_fought = 0, g_decided = 0;  // who looks at his enemy just now; how often one of ours thought as in a duel
int parts_of_it() {  // of the duel's thinking that ordinary soldiers get (for tests)
    static const int parts = std::getenv("DW4_DUEL_PARTS") ? std::atoi(std::getenv("DW4_DUEL_PARTS")) : 4;
    return parts;
}
// Is the one he is after an officer? (the member he looks at is +4, a member's person +9)
bool officer(std::uint32_t person) { return person < people() && ld32(character(person) + 0x19C) < 300; }
bool after_an_officer(std::uint32_t member) {
    const std::uint32_t whom = ld32(member + 4), first = members();
    return whom >= first && whom < first + people() * here().member_size && officer(ld8_wide(whom + 9));
}
bool duels(std::uint32_t member, int part = 1) {
    static const bool off = std::getenv("DW4_NO_DUELS") != nullptr;  // for tests
    const std::uint32_t i = (member - members()) / here().member_size;
    return !off && !g_mine.empty() && i < g_taught.size() && g_taught[i].duels && (g_taught[i].leads || (parts_of_it() == 4 ? part == 1 || after_an_officer(member) : part <= parts_of_it()));
}
void teach() {
    g_taught.resize(people());
    for (std::uint32_t i = 0; i < people(); ++i) {
        const std::uint32_t member = member_record(i);
        Taught &t = g_taught[i];
        const int k = mine_of(ld32(member));
        if (k < 0) {
            t = {};
            continue;
        }
        const Mine &m = g_mine[static_cast<std::size_t>(k)];
        const std::uint8_t is = ld8(member + kSkill);
        if (!t.known || is != t.now) t.own = std::min<std::uint8_t>(is, kBest);
        t.known = true, t.leads = m.leader != 0xFFFF && ld32(character(i) + 0x19C) == m.leader;
        const int level = gear::on() ? gear::kit(m.who, m.unit).level() : 1;
        // (with the manual everybody who fights hand to hand: the duel's thoughts know nothing of bows, bombs and machines)
        const auto hand_to_hand = [](gear::Family f) { return f == gear::sword || f == gear::spear || f == gear::pike; };
        t.duels = level >= gear::kMostLevel && (t.leads || (g_taken.manual(m.player) && hand_to_hand(gear::family_of(m.unit))));
        t.now = static_cast<std::uint8_t>(t.own + ((kBest - t.own) * (level - 1) + (gear::kMostLevel - 1) / 2) / (gear::kMostLevel - 1));
        st8(member + kSkill, t.now);
        if (m.leader != 0xFFFF && ld32(character(i) + 0x19C) == m.leader && i < std::size(g_life)) {
            const std::uint32_t life = ld16(character(i) + 0x1DE) >> 4;
            if (life < g_life[i]) g_lost += g_life[i] - life;
            g_life[i] = life;
        }
    }
}
}  // namespace

void hit(std::uint32_t by, std::uint32_t whom, bool fell) {
    ++g_blows[by], g_felled[by] += fell;
    const auto leads = [](std::uint32_t i) { return i < g_taught.size() && g_taught[i].known && g_taught[i].leads; };
    if (g_mine.empty()) return;
    if (by < g_taught.size() && g_taught[by].known && !leads(by)) ++g_all_hits, g_all_falls += fell;
    if (whom < g_taught.size() && g_taught[whom].known && !leads(whom)) ++g_all_got, g_all_lost += fell;
    if (by < g_taught.size() && g_taught[by].known && !leads(by) && officer(whom)) ++g_at_officers;
    if (whom < g_taught.size() && g_taught[whom].known && !leads(whom) && officer(by)) ++g_from_officers;
    if (leads(by)) ++g_hits, g_falls += fell;
    if (leads(whom)) ++g_got;
}
void thinks(std::uint32_t member) { g_thinks = member; }
// 0x2DAB10: what he is able to, by his skill
std::uint32_t abilities(Cpu &c) {
    if (!duels(g_thinks)) return 0;
    st32(ld32(where().able_now ? where().able_now : c.r[28].w[0] - 0x7E7C), ld32(where().duel_able + std::min(c.r[4].w[0], kBest) * 4));
    return c.r[31].w[0] | kReturn;
}
namespace {
// One of ours who leads, with an enemy within reach: may he fight as in a duel? Not while he stands, walks somewhere, was called back, or is out of the fight
bool may_duel(Guest &g, std::uint32_t member) {
    const auto ask = [&](std::uint32_t what) { return g.arg(0, member), g.call(what); };
    const std::uint32_t state = ask(where().does);
    ++g_states[std::min(state, 31u)];
    if (state == 3 || state == 4 || state == 8 || ld32(ld32(member) + kFlags) & 0xC0 || ask(where().lies)) return false;
    g.arg(0, ask(where().cell_of));
    if (!g.call(where().seen)) return ++g_unseen, false;  // nobody looks: they fight in numbers there
    return ask(where().enemy_near) != 0;
}
}  // namespace

// 0x16E270: a person between two thoughts, a0 his member record
std::uint32_t between_thoughts(Cpu &c) {
    const std::uint32_t member = c.r[4].w[0];
    if (!duels(member, 2)) return 0;
    Guest g(c);
    if (!may_duel(g, member)) return 0;
    g.arg(0, member), g.call(where().duel_between), ++g_fought;
    return c.r[31].w[0] | kReturn;
}
// 0x16E960: his thought, once in eight pictures. A soldier's squad has a soldier's: he waits a lot. The duel's is 0x222B70; what the game's own does before that comes first (where he is, on
// the two grids of the land)
std::uint32_t full_thought(Cpu &c) {
    const std::uint32_t member = c.r[4].w[0];
    static const bool count = std::getenv("DW4_FORCE_LOG") != nullptr;
    if (const std::uint32_t i = (member - members()) / here().member_size; count && i < g_taught.size() && g_taught[i].known && !g_taught[i].leads) {
        Guest g(c);
        g.arg(0, member);
        if (g.call(where().enemy_near)) ++g_in_reach, g_officer_in_reach += after_an_officer(member);
    }
    if (!duels(member, 3)) return 0;
    Guest g(c);
    if (!may_duel(g, member)) return 0;
    g.arg(0, member);
    const std::uint32_t at = g.call(where().place);
    g.arg(0, member), g.call(where().looks_round);
    for (const auto &[cell, how] : {std::pair{5000.0f, where().large_cell}, std::pair{1000.0f, where().small_cell}}) {
        g.arg(0, member), g.arg(1, static_cast<std::uint32_t>(static_cast<int>(ldf(at) / cell)) & 0xFF), g.arg(2, static_cast<std::uint32_t>(static_cast<int>(ldf(at + 4) / cell)) & 0xFF);
        g.call(how);
    }
    g.arg(0, member), g.call(where().duel_thought), ++g_decided;
    return c.r[31].w[0] | kReturn;
}

std::uint32_t orders(Cpu &c) {
    const bool xl = running() == Game::Xl;
    if (xl) loot::falls(c);
    if (g_mine.empty()) return 0;
    if (xl && !loot::continues(c)) gear::first_picture();
    teach();
    for (std::uint32_t p = 0; p < 2; ++p) {
        if (!there(p)) continue;
        Guest g(c);
        g.arg(0, p);
        const std::uint32_t players = g.call(where().players_squad);
        if (!is_squad(players)) continue;
        const float x = ldf(players + kPlace), z = ldf(players + kPlace + 4), way = ldf(players + 0x30);
        const int order = ld8(where().order + p * 0x20) % 3, wanted_state = order == kFollow ? 3 : 2;
        int k = 0;
        for (Mine &m : g_mine) {
            if (m.player != p) continue;
            const int place = k++;
            if (ld32(m.squad + kFlags) & 0x20 || !ld8(m.squad + kPeople)) continue;
            const bool fresh = order != m.order;
            if (fresh && order != kFollow) {
                // side by side, the first in the middle
                const float sx = std::sin(way), sz = std::cos(way);
                float aside = static_cast<float>((place + 1) / 2 * (place & 1 ? 1 : -1)) * 350;
                for (int i = 0; i < 4; ++i, aside /= 2)  // as far out as there is room
                    if (m.x = x + sz * aside, m.z = z - sx * aside; can_stand(c, m.x, m.z)) break;
                if (order == kMarch) march(c, m, sx, sz);
            }
            if (fresh || ld8(m.squad + kState) != wanted_state) {
                if (fresh) std::fprintf(stderr, "[force] %llu: player %u, squad %u: %s, %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), p + 1, m.row, order == kMarch ? "march" : order == kFollow ? "follow" : "hold", static_cast<double>(m.x), static_cast<double>(m.z));
                give(c, m, order, players);
                m.order = order;
            }
            // whoever marches and does not get on, without an enemy, looks for another way: people stand in one another's way
            if (order == kMarch && !fresh) {
                const float sx = ldf(m.squad + kPlace), sz = ldf(m.squad + kPlace + 4);
                if (std::hypot(sx - m.was_x, sz - m.was_z) > 250 || ld32(m.squad) != ld32(m.squad + 4) || std::hypot(sx - m.x, sz - m.z) < 1500) m.was_x = sx, m.was_z = sz, m.still = 0;
                else if (++m.still > 30) give(c, m, order, players), m.still = 0, ++m.again;
            }
            // whoever follows and is far behind comes without looking at the enemy, as the game's bodyguards do
            if (order == kFollow) {
                const float away = std::hypot(ldf(m.squad + kPlace) - x, ldf(m.squad + kPlace + 4) - z);
                if (!m.runs && away > 4000) st32(m.squad + kFlags, ld32(m.squad + kFlags) | 0xC0), m.runs = true;
                else if (m.runs && away < 800) st32(m.squad + kFlags, ld32(m.squad + kFlags) & ~0xC0u), m.runs = false;
            }
        }
        around(c, p, x, z, way);
    }
    static const char *log = std::getenv("DW4_FORCE_LOG");
    if (static std::uint64_t last = 0; log && frame_count() - last > 300) {
        last = frame_count();
        for (const Mine &m : g_mine) {
            int least = 99, most = -1, best = -1, own = 99;
            for (std::uint32_t i = 0; i < g_taught.size(); ++i)
                if (g_taught[i].known && ld32(member_record(i)) == m.squad) {
                    const int now = ld8(member_record(i) + kSkill);
                    if (g_taught[i].duels) best = now;
                    else least = std::min(least, now), most = std::max(most, now), own = std::min<int>(own, g_taught[i].own);
                }
            std::fprintf(stderr, "[force] %llu: squad %u: skill %d to %d, their own %d, who leads %d; thought as in a duel %u times, decided %u\n", static_cast<unsigned long long>(last), m.row, least, most, own, best, g_fought, g_decided);
        }
        std::fprintf(stderr, "[force] leaders: %u blows hit, %u fell by them, %u blows got, %u life lost; their people: %u hit, %u fell by them, %u got, %u of them fell; %u of these at officers, %u from officers; %u thoughts in reach, %u of an officer\n", g_hits, g_falls, g_got, g_lost, g_all_hits, g_all_falls, g_all_got, g_all_lost, g_at_officers, g_from_officers, g_in_reach, g_officer_in_reach);
        std::fprintf(stderr, "[force] leaders between two thoughts: not seen %u;", g_unseen);
        for (int i = 0; i < 32; ++i)
            if (g_states[i]) std::fprintf(stderr, " %d: %u", i, g_states[i]);
        std::fprintf(stderr, "\n");
        for (std::uint32_t p = 0; p < 2; ++p) {  // how near they stand to the player
            if (!there(p)) continue;
            Guest g(c);
            g.arg(0, p);
            const std::uint32_t players = g.call(where().players_squad);
            int near_by = 0, close = 0, all = 0;
            for (std::uint32_t i = 0; i < people(); ++i)
                if (const std::uint32_t q = member_record(i); mine_of(ld32(q)) >= 0) {
                    const float d = std::hypot(ldf(character(ld8(q + 9))) - ldf(players + kPlace), ldf(character(ld8(q + 9)) + 8) - ldf(players + kPlace + 4));
                    ++all, near_by += d < 400, close += d < 200;
                }
            std::fprintf(stderr, "[force] %llu player %u: %d people of the units, %d within 400, %d within 200; he is at %.0f %.0f and looks %.2f\n", static_cast<unsigned long long>(last), p + 1, all, near_by, close, static_cast<double>(ldf(players + kPlace)), static_cast<double>(ldf(players + kPlace + 4)), static_cast<double>(ldf(players + 0x30)));
        }
        for (const Mine &m : g_mine)
            std::fprintf(stderr, "[force] %llu squad %u at %.0f %.0f people %u state %u again %d flags %X life %u attack %u defence %u, wants %.0f %.0f; small %u target %X given %X goal %.0f %.0f cells %08X %08X %08X\n", static_cast<unsigned long long>(last), m.row, static_cast<double>(ldf(m.squad + kPlace)),
                         static_cast<double>(ldf(m.squad + kPlace + 4)), ld8(m.squad + kPeople), ld8(m.squad + kState), m.again, ld32(m.squad + kFlags), ld16(m.squad + 0x3A), ld8(m.squad + 0x51), ld8(m.squad + 0x52), static_cast<double>(m.beside_x), static_cast<double>(m.beside_z), static_cast<unsigned>(ld8(m.squad + 0x64)), ld32(m.squad), ld32(m.squad + 4), static_cast<double>(ldf(m.squad + 0x28)), static_cast<double>(ldf(m.squad + 0x2C)), ld32(m.squad + 0x40), ld32(m.squad + 0x44), ld32(m.squad + 0x48));
    }
    return 0;
}

// 0x147FA0: the battle is written down to be continued later
std::uint32_t middle_saved(Cpu &) {
    if (running() != Game::Xl || !complete_edition()) return 0;
    load();
    g_middle = g_taken, save(), loot::middle_saved(), dw2::middle_saved();
    return 0;
}

// 0x140240: which squad is the officer who may join the player's side later: always the last row. The game gives his people a green light (0x1C70E8), so they
// must not be taken for one of ours behind him
std::uint32_t last_row(Cpu &c) {
    if (g_mine.empty()) return 0;
    set(c.r[2], ld32(kRowCount) - 1 - static_cast<std::uint32_t>(g_mine.size()));
    return c.r[31].w[0] | kReturn;
}

// 0x15FB90, a0 a squad: may it enter the next piece of land? No more than eight squads and some 28 people of a side are let into one of 5,000 x 5,000. The player
// and whoever is called back may always; the force too, or six units beside him wait for one another and never march
std::uint32_t may_enter(Cpu &c) {
    if (g_mine.empty() || mine_of(c.r[4].w[0]) < 0) return 0;
    set(c.r[2], where().may_enter);
    return c.r[31].w[0] | kReturn;
}

// 0x16F4B4, s0 the squad of an archer, v0 what it does: the game's archers keep their place and only walk when they fall back (9 and 11). Those of the force
// come along like everybody else (2, 3 and 5 are on the way), and shoot when their squad fights
std::uint32_t archers_walk(Cpu &c) {
    const std::uint32_t does = c.r[2].w[0];
    if (g_mine.empty() || (does != 2 && does != 3 && does != 5) || mine_of(c.r[16].w[0]) < 0) return 0;
    return where().archers;
}

// 0x19AB00: does the person s1 get a name (s6) and a life bar (s7)? s5 the player's part of it
std::uint32_t bar_asked(Cpu &c) {
    const std::uint32_t who = ld16(c.r[17].w[0] + 0x398);
    const bool asked = ld32(c.r[21].w[0] + 0x6B40) != 0;
    bool named = c.r[22].w[0] != 0;  // the game would write his name
    if (is_mine(who)) set(c.r[22], 0), set(c.r[23], asked);
    bool bar = c.r[23].w[0] != 0;
    bars::decide(who, asked, named, c.r[21].w[0] != 0x4F0640, bar);
    set(c.r[23], bar);
    if (!named) set(c.r[22], 0);
    return 0;
}
bool one_of(std::uint32_t squad) { return !g_mine.empty() && mine_of(squad) >= 0; }
bool is_mine(std::uint32_t who) { return !g_mine.empty() && who < people() && mine_of(ld32(member_record(who))) >= 0; }

// 0x19B050, the end of 0x19AEA0: the life bar a1 is ready and about to be sent; the person is the caller's s1, kept at sp + 0x10. The game's own colour for the player's side is a blue green, the
// same for everybody on it. His own units are to be told from the others: they get the green in which the game writes the names of the bodyguards (0x19B080)
std::uint32_t bar_coloured(Cpu &c) {
    if (static const bool log = std::getenv("DW4_BAR_LOG") != nullptr; log) {  // for tests: from how far away bars are seen, and how strongly
        static std::uint64_t at_frame = 0;
        static std::array<int, 40> strength{}, many{};
        if (frame_count() != at_frame) {
            if (frame_count() % 30 == 0) {
                std::fprintf(stderr, "[bars] %llu:", static_cast<unsigned long long>(frame_count()));
                for (int i = 0; i < 40; ++i)
                    if (many[i]) std::fprintf(stderr, " %d: %d x %d", i * 250, many[i], strength[i] / many[i]);
                std::fprintf(stderr, "\n");
            }
            at_frame = frame_count(), strength = {}, many = {};
        }
        const std::uint32_t man = ld16(ld32(c.r[29].w[0] + 0x10) + 0x398), view = ld8(0x55B850);
        if (man < people() && view < people()) {
            const float away = std::hypot(ldf(character(man)) - ldf(character(view)), ldf(character(man) + 8) - ldf(character(view) + 8));
            const auto i = static_cast<std::size_t>(std::min(away / 250, 39.0f));
            ++many[i], strength[i] += static_cast<int>(ld32(c.r[5].w[0] + 0xF8) >> 24);
        }
    }
    if (g_mine.empty()) return 0;
    inside::green(c.r[5].w[0], ld16(ld32(c.r[29].w[0] + 0x10) + 0x398));
    return 0;
}
void inside::green(std::uint32_t packet, std::uint32_t who) {
    const std::uint32_t at = packet + 0xF8;
    if (g_mine.empty() || who >= people() || mine_of(ld32(member_record(who))) < 0 || (ld32(at) & 0xFFFFFF) != 0x69772D) return;
    st32(at, (ld32(at) & 0xFF000000) | 0x208020);
    static bool told = false;
    if (!told) told = true, std::fprintf(stderr, "[force] green life bars for the player's units\n");
}

// The overview of EQUIPMENT (0x23CBC0, s7 the box) shows name, number, weapon and colour of the bodyguards. With the force: how many units there are, and
// nothing in the two lines below. 0x23D198 is right behind the asking for the name, 0x21E6C0 sends the finished packet
std::uint32_t overview_name(Cpu &c) {
    if (!on() || never_here(c)) return 0;  // a mode or a stage without bodyguards: what the game shows there
    const std::uint32_t box = c.r[23].w[0], who = ld32(box + 0x890C);
    for (std::uint32_t p = 0; p < 2; ++p) {
        if (!there(p) || number_of(p) != who) continue;
        std::uint32_t units = 0;
        for (const Slot &s : force_of(c, p)) units += s.unit < kUnitCount;
        st32(box + 0x8968, units);
        std::uint32_t i = 0;
        for (const char *s = "Troops"; *s; ++s) st8(kText + 0x200 + i++, static_cast<std::uint8_t>(*s));
        st8(kText + 0x200 + i, 0), set(c.r[2], kText + 0x200);
        break;
    }
    return 0;
}
void overview_sent(Cpu &c) {
    if (!on() || (c.r[31].w[0] & ~3u) != 0x23D5B0 || never_here(c)) return;
    for (const std::uint32_t at : {0x8738u, 0x87C8u, 0x8858u, 0x88E8u})  // corner and corner in one place: nothing is drawn
        for (std::uint32_t i = 0; i < 8; i += 4) st32(c.r[23].w[0] + at + 0x10 + i, ld32(c.r[23].w[0] + at + i));
}

// 0x623D30, the results: the page of the bodyguards, there are none
std::uint32_t guards_page(Cpu &c) {
    if (!g_taken.on || ld32(0x623D30) != 0x27BDFFA0u) return 0;
    set(c.r[2], 0);
    return c.r[31].w[0] | kReturn;
}

// The results of a battle that was won: who fought in it?
void battle_won() {
    if (running() != Game::Xl || !complete_edition()) return;
    load();
    std::uint32_t d = 0;
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0; i < std::min<std::uint32_t>(ld32(kPlanCount + side * 4), 255); ++i) {
            const std::uint32_t at = ld32(kPlans + side * 4) + i * 12, r = ld16(at + 4);
            if (at >= kMyPlans && at < kMyPlans + 0x1000 && i >= ld32(kPlanCount) - std::min<std::uint32_t>(ld32(kPlanCount), static_cast<std::uint32_t>(g_mine.size()))) continue;  // ours do not count
            if (r >= 462 && r <= 469) d |= turbans;
            if (r >= 475 && r <= 488) d |= nanman;
            if (r == 493 || r == 494) d |= amazons;
        }
    if ((g_deeds | d) == g_deeds) return;
    g_deeds |= d, save();
    std::fprintf(stderr, "[force] what has been done: %u\n", g_deeds);
}


// ---------------------------------------------------------------- the page

namespace {
struct Page {
    bool open = false, picking = false;
    bool equipping = false;   // what the soldiers of this row carry, instead of who they are
    std::uint32_t player = 0, back = 0;
    int row = 0, column = 0;  // which unit; its soldiers or who leads it
    int line = 0;             // while equipping: which line of it
    int place = 0;            // and what that is: 0 the weapon, 1 to 5 the items, -1 the weapon of the officer who leads them
    int choice = 0, top = 0;
    // A weapon of soldiers is made better with another one: which one is given up, which bonus of it goes over, and in which place
    enum Work { none, feeding, passing, placing } work = none;
    bool asking = false;      // the last question. Without any work: is the weapon to be thrown away?
    std::uint32_t base = 0, fed = 0;
    int from = 0, to = 0;
    int kept[3] = {};         // where the cursor was in the lists before
    int still = 0;            // for so many pictures the cursor has not moved
    Force force{};
} g_page;
constexpr int kLine = 22;
int rows_here() { return g_page.equipping && g_page.place <= 0 ? 6 : 11; }  // below a list of weapons there is the picture of one

std::string record_name(std::uint32_t record) {
    std::string s;
    for (std::uint32_t at = ld32(0x3345B0 + name_of_record(record) * 4); at && s.size() < 30 && ld8(at); ++at) s += static_cast<char>(ld8(at));
    return s;
}
std::string officer_name(int officer) { return samurai(officer) ? kLeaders[officer - kSamurai].name : !officer ? "None" : officer <= kBodies ? kOfficers[officer - 1].name : record_name(static_cast<std::uint32_t>(officer - kFamous)); }
constexpr const char *kDyes[] = {"Army", "Blue", "Red", "Green", "Purple", "Gray", "Yellow"};
std::string rank_name(int rank) { return rank >= 16 ? "the highest rank" : "Rank " + std::to_string(16 - rank); }  // the game counts them down

std::uint32_t whose() { return loot::person(number_of(g_page.player)); }
int unit_here() { return g_page.force[static_cast<std::size_t>(g_page.row)].unit; }
int points(const Cpu &c) { return points_at(rank_of(c, number_of(g_page.player))); }
int spent(bool with_this_row) {
    int sum = 0;
    for (int i = 0; i < kSlots; ++i)
        if (with_this_row || i != g_page.row) sum += cost_of(g_page.force[static_cast<std::size_t>(i)].officer);
    return sum;
}

// The lines while equipping
std::vector<int> lines() {
    std::vector<int> all = {0};
    if (const int officer = g_page.force[static_cast<std::size_t>(g_page.row)].officer; may_carry(officer)) all.insert(all.begin(), -1);
    for (int i = 1; i <= gear::kPlaces; ++i) all.push_back(i);
    return all;
}

struct Option {
    int value;            // while equipping the number of the weapon, or one more than the kind of item; 0 none
    bool allowed;
};
// Would the one be any better with the other?
bool can_give(const loot::Weapon &base, const loot::Weapon &fed) {
    if (!loot::bonus_count(fed)) return gear::power(gear::joined(base, fed, 0, 0)) > gear::power(base);
    return std::any_of(std::begin(fed.bonus), std::end(fed.bonus), [](const loot::Bonus &b) { return b.kind < loot::kNoBonus && gear::useful(unit_here(), b.kind); });
}
// What there is to choose from in the column of the cursor
std::vector<Option> options(const Cpu &c) {
    const Page &p = g_page;
    std::vector<Option> list;
    if (p.work == Page::feeding) {
        const loot::Weapon *base = gear::arm(p.base);
        std::vector<const loot::Weapon *> all;
        for (const loot::Weapon &w : gear::arms())
            if (w.id != p.base && !gear::carried(w.id)) all.push_back(&w);
        std::stable_sort(all.begin(), all.end(), [](const auto *a, const auto *b) { return a->worth() < b->worth(); });  // the poorest first: that is what one gives up
        for (const auto *w : all) list.push_back({static_cast<int>(w->id), base && can_give(*base, *w)});
        return list;
    }
    if (p.work == Page::passing || p.work == Page::placing) {
        if (const loot::Weapon *w = gear::arm(p.work == Page::passing ? p.fed : p.base))
            for (int i = 0; i < 4; ++i)
                if (w->bonus[i].kind < loot::kNoBonus) list.push_back({i, p.work == Page::placing || gear::useful(unit_here(), w->bonus[i].kind)});
        return list;
    }
    if (p.equipping) {
        list.push_back({0, true});
        if (p.place <= 0) {
            std::vector<const loot::Weapon *> fit;
            for (const loot::Weapon &w : p.place ? loot::all() : gear::arms())
                if (p.place || w.kind == gear::kFirstKind + gear::family_of(unit_here())) fit.push_back(&w);
            std::stable_sort(fit.begin(), fit.end(), [](const auto *a, const auto *b) { return a->worth() > b->worth(); });
            for (const auto *w : fit) list.push_back({static_cast<int>(w->id), !p.place || w->id != loot::carried_by(p.player)});
        } else {
            const gear::Kit k = gear::kit(whose(), unit_here());
            for (int kind = 0; kind < gear::kItemKinds; ++kind) {
                if (!gear::useful(unit_here(), kind)) continue;
                bool twice = false;  // one of a kind, as with the characters
                for (int n = 0; n < k.places(); ++n) twice |= n != p.place - 1 && k.item[static_cast<std::size_t>(n)] == kind + 1;
                list.push_back({kind + 1, gear::best(kind) >= 0 && !twice});
            }
        }
        return list;
    }
    if (p.column == 0) {
        const int rank = rank_of(c, number_of(p.player));
        const std::uint32_t done = deeds(c);
        for (int i = 0; i < kUnitCount; ++i)
            if (there_is(i)) list.push_back({i, may_have(i, rank, done)});
        return list;
    }
    const int left = points(c) - spent(false);
    for (int i = 0; i <= kBodies; ++i) list.push_back({i, cost_of(i) <= left});
    for (int i = 0; i < kCharacters; ++i)
        if (may_lead(p.player, kFamous + i)) list.push_back({kFamous + i, cost_of(kFamous + i) <= left});
    for (int i = kSamurai; i < kSamurai + swguards::kLeaderCount; ++i)
        if (may_lead(p.player, i)) list.push_back({i, cost_of(i) <= left});
    return list;
}
int value_now() {
    const Page &p = g_page;
    if (p.equipping) {
        const gear::Kit k = gear::kit(whose(), unit_here());
        if (p.place < 0) return static_cast<int>(p.force[static_cast<std::size_t>(p.row)].arm);
        return static_cast<int>(p.place ? k.item[static_cast<std::size_t>(p.place - 1)] : k.arm);
    }
    return p.column ? p.force[static_cast<std::size_t>(p.row)].officer : unit_here();
}

// Words one after the other, on two lines if there are too many for one
std::string folded(const std::vector<std::string> &words, int width) {
    std::string all, line;
    for (const std::string &w : words) {
        const std::string longer = line.empty() ? w : line + ",  " + w;
        if (!line.empty() && pieces::width_of(longer) > width) all += line + ",\n", line = w;
        else line = longer;
    }
    return all + line;
}
const loot::Weapon *weapon_there(int id) {
    if (g_page.place == 0) return gear::arm(static_cast<std::uint32_t>(id));
    for (const loot::Weapon &w : loot::all())
        if (id && w.id == static_cast<std::uint32_t>(id)) return &w;
    return nullptr;
}
std::string about_gear(const Option &o) {
    static constexpr const char *kShort[13] = {"Life", "Musou", "Attack", "Defense", "Speed", "Jump", "Bow", "Arrow guard", "Mounted", "Mount guard", "Luck", "Musou fill", "Musou hit"};
    if (!o.value) return g_page.place > 0 ? "Nothing." : g_page.place ? "What the officer always has." : "What they always have.";
    std::string s;
    if (g_page.place <= 0) {
        const loot::Weapon *w = weapon_there(o.value);
        if (!w) return "";
        if (!o.allowed) return "You carry it yourself.";
        std::vector<std::string> words = {"Power +" + std::to_string(g_page.place ? loot::weapon_power(*w) : gear::power(*w))};
        if (const int who = g_page.force[static_cast<std::size_t>(g_page.row)].officer; g_page.place && who >= kFamous && in_battle(static_cast<std::uint32_t>(who - kFamous))) return "Not in this battle:\n" + officer_name(who) + " fights here himself.";
        for (const loot::Bonus &b : w->bonus)
            if (b.kind < 13) words.push_back(std::string(kShort[b.kind]) + " +" + std::to_string(gear::amount(b.kind, b.level)));
        return folded(words, 316);
    }
    const int kind = o.value - 1, level = gear::best(kind);
    if (level < 0) return "Not found yet.\nOfficers may leave one.";
    s = gear::effect(kind, level);
    return o.allowed ? s : s + "\nThey carry it already.";
}
std::string about(const Cpu &c, const Option &o) {
    if (g_page.work >= Page::passing) {
        const loot::Weapon *base = gear::arm(g_page.base);
        if (!o.allowed) return "Of no use to these soldiers.";
        return !base ? "" : (g_page.work == Page::passing ? "Goes over to\n" : "Is replaced on\n") + gear::name(c, *base) + ".";
    }
    if (g_page.work == Page::feeding && !o.allowed) return "It would make no difference.";
    if (g_page.equipping) return about_gear(o);
    if (g_page.column == 0) {
        const Unit &u = kUnits[o.value];
        if (!g_page.picking && gear::on()) {
            const gear::Kit k = gear::kit(whose(), o.value);
            const std::string level = "Level " + std::to_string(k.level());
            return k.level() >= gear::kMostLevel ? level + ", the highest." : level + ". " + std::to_string(gear::kKillsForLevel - static_cast<int>(k.kills) % gear::kKillsForLevel) + " K.O. of theirs\nto the next level.";
        }
        if (!o.allowed) return u.deed ? u.how : "From " + rank_name(u.rank) + " on.";
        if (u.soldier == 3000 + static_cast<int>(swguards::giant)) return "Giants who fight with bare hands.\nThree, or more with larger squads.";
        if (u.soldier == 3000 + static_cast<int>(swguards::fire_ninja)) return "They throw bombs.";
        return u.kind == 2 || u.kind == 3 ? "They shoot from a distance." : u.kind == 7 ? "A machine that breathes fire.\nTwo or three with larger squads." : "They fight at close quarters.";
    }
    const int all = points(c), left = all - spent(false), cost = cost_of(o.value);
    if (!o.value) return "One of their own leads them.\nLeader points: " + std::to_string(left) + " of " + std::to_string(all) + " left.";
    const std::string costs = "Costs " + std::to_string(cost) + (cost == 1 ? " leader point.\n" : " leader points.\n");
    return costs + "You have " + std::to_string(left) + " of " + std::to_string(all) + (o.allowed ? " for this unit." : " left.");
}

void sound(const Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(0x19A800);
}
void help(const Cpu &c) {
    Guest g(c);
    g.arg(0, 0), g.arg(1, 0xFFFE), g.arg(2, 1), g.call(0x1B0660);
}

void take(int value) {
    Page &p = g_page;
    if (p.equipping && p.place < 0) {
        for (Slot &s : p.force)
            if (value && s.arm == static_cast<std::uint32_t>(value)) s.arm = 0;  // one of them can have it
        p.force[static_cast<std::size_t>(p.row)].arm = static_cast<std::uint32_t>(value);
        g_forces[whose()] = p.force;
        return save();
    }
    if (p.equipping) {
        gear::Kit k = gear::kit(whose(), unit_here());
        if (p.place) k.item[static_cast<std::size_t>(p.place - 1)] = static_cast<std::uint8_t>(value);
        else k.arm = static_cast<std::uint32_t>(value);
        if (p.place && value) gear::seen_item(value - 1);
        else gear::seen(static_cast<std::uint32_t>(value));
        gear::wear(whose(), unit_here(), k);
        return;
    }
    Slot &s = p.force[static_cast<std::size_t>(p.row)];
    if (p.column == 0) s.unit = static_cast<std::uint8_t>(value);
    else {
        if (s.officer != value) s.arm = 0;
        s.officer = static_cast<std::uint8_t>(value);
        for (int i = 0; i < kSlots && once_only(value); ++i)  // one character is there once
            if (Slot &o = p.force[static_cast<std::size_t>(i)]; i != p.row && o.officer == value) o.officer = 0, o.arm = 0;
    }
    g_forces[whose()] = p.force;
    save();
}

// While one weapon is made better with another, or is about to be thrown away
void work_buttons(const Cpu &c, std::uint32_t pressed, std::uint32_t repeated) {
    Page &p = g_page;
    p.still = pressed || repeated ? 0 : p.still + 1;
    const auto to_list = [&](Page::Work work, int choice) {
        p.work = work, p.asking = false;
        p.choice = std::clamp(choice, 0, std::max<int>(static_cast<int>(options(c).size()) - 1, 0));
        p.top = std::clamp(p.top, std::max(0, p.choice - rows_here() + 1), p.choice);
    };
    if (p.asking) {
        if (pressed & 0x1000) p.asking = false, sound(c, 4), help(c);
        else if (pressed & 0x4000) {
            if (p.work) gear::join(c, p.base, p.fed, p.from, p.to);
            else gear::discard(c, p.fed);
            to_list(Page::none, p.work ? p.kept[0] : p.choice);
            const auto list = options(c);
            for (std::size_t i = 0; i < list.size(); ++i)
                if (p.base != p.fed && list[i].value == static_cast<int>(p.base)) to_list(Page::none, static_cast<int>(i));
            sound(c, 5), help(c);
        }
        return;
    }
    const auto list = options(c);
    const int n = static_cast<int>(list.size());
    if (pressed & 0x1000) {
        const auto before = static_cast<Page::Work>(p.work - 1);
        to_list(before, p.kept[before]);
        sound(c, 4), help(c);
    } else if (repeated & 0x50 && n > 1) to_list(p.work, (p.choice + (repeated & 0x40 ? 1 : n - 1)) % n), sound(c, 0);
    else if (repeated & 0xA0 && n > rows_here()) to_list(p.work, p.choice + (repeated & 0x20 ? rows_here() : -rows_here())), sound(c, 0);
    else if (pressed & 0x4000) {
        const Option o = list[static_cast<std::size_t>(p.choice)];
        const loot::Weapon *base = gear::arm(p.base), *fed = gear::arm(p.work == Page::feeding ? static_cast<std::uint32_t>(o.value) : p.fed);
        if (!o.allowed || !base || !fed) return sound(c, 7);
        if (p.work == Page::feeding) {
            p.fed = fed->id, p.from = p.to = 0;
            if (loot::bonus_count(*fed)) p.kept[1] = p.choice, to_list(Page::passing, 0);
            else p.asking = true;
        } else if (p.work == Page::passing) {
            p.from = o.value, p.to = loot::place_for(*base, fed->bonus[p.from]);
            if (p.to < 0) p.to = 0, p.kept[2] = p.choice, to_list(Page::placing, 0);
            else p.asking = true;
        } else p.to = o.value, p.asking = true;
        sound(c, 3), help(c);
    }
}

// The buttons. False: he goes back
bool buttons(const Cpu &c) {
    Page &p = g_page;
    const std::uint32_t shift = p.player * 16, pressed = ld32(0x362D18) >> shift, repeated = ld32(0x362D1C) >> shift;
    const auto at_choice = [&] {
        const auto list = options(c);
        p.choice = p.top = 0;
        for (std::size_t i = 0; i < list.size(); ++i)
            if (list[i].value == value_now()) p.choice = static_cast<int>(i);
    };
    if (p.picking && (p.work || p.asking)) return work_buttons(c, pressed, repeated), true;
    if (p.picking) {
        const auto list = options(c);
        const int n = static_cast<int>(list.size());
        const auto id = static_cast<std::uint32_t>(list[static_cast<std::size_t>(p.choice)].value);
        if (p.equipping && p.place == 0 && pressed & 0x8800) {
            p.base = p.fed = id, p.still = 0;
            if (pressed & 0x800) {  // thrown away: nothing that somebody has
                if (!id || gear::carried(id)) return sound(c, 7), true;
                p.asking = true;
            } else {
                p.work = Page::feeding;
                if (!id || options(c).empty()) return p.work = Page::none, sound(c, 7), true;
                p.kept[0] = p.choice, p.choice = p.top = 0;
            }
            return sound(c, 3), help(c), true;
        }
        if (pressed & 0x1000) p.picking = false, sound(c, 4), help(c), at_choice();
        else if (repeated & 0x50) p.choice = (p.choice + (repeated & 0x40 ? 1 : n - 1)) % n, sound(c, 0);
        else if (repeated & 0xA0 && n > rows_here()) p.choice = std::clamp(p.choice + (repeated & 0x20 ? rows_here() : -rows_here()), 0, n - 1), sound(c, 0);
        else if (pressed & 0x4000) {
            if (const Option &o = list[static_cast<std::size_t>(p.choice)]; !o.allowed) sound(c, 7);
            else take(o.value), p.picking = false, sound(c, 3), help(c), at_choice();
        }
    } else if (p.equipping) {
        const auto all = lines();
        const int n = static_cast<int>(all.size()) - gear::kPlaces + gear::kit(whose(), unit_here()).places();
        if (pressed & 0x1000) p.equipping = false, sound(c, 4), help(c);
        else if (repeated & 0x50) p.line = (p.line + (repeated & 0x40 ? 1 : n - 1)) % n, p.place = all[static_cast<std::size_t>(p.line)], sound(c, 0);
        else if (pressed & 0x4000) p.picking = true, sound(c, 3), help(c);
        at_choice();
    } else {
        const int room = slots(rank_of(c, number_of(p.player)));
        if (pressed & 0x1000) return sound(c, 4), false;
        if (repeated & 0x50) p.row = (p.row + (repeated & 0x40 ? 1 : room - 1)) % room, sound(c, 0);
        else if (repeated & 0xA0) p.column ^= 1, sound(c, 0);
        else if (pressed & 0x4000) p.picking = true, sound(c, 3), help(c);
        else if (pressed & 0x2000) {
            p.force[0].dye = static_cast<std::uint8_t>((p.force[0].dye + 1) % std::size(kDyes));
            g_forces[whose()] = p.force, save(), sound(c, 0);
        } else if (pressed & 0x8000 && gear::on()) p.equipping = true, p.line = 0, p.place = lines()[0], sound(c, 3), help(c);
        at_choice();
    }
    p.top = std::clamp(p.top, std::max(0, p.choice - rows_here() + 1), p.choice);
    p.still = pressed || repeated ? 0 : p.still + 1;
    return true;
}
}  // namespace

// The picture of the weapon under the cursor
static std::uint32_t picture_here(const Cpu &c) {
    if (!g_page.equipping || g_page.place > 0) return gear::kNoPicture;
    const auto list = options(c);
    const int id = g_page.work == Page::passing ? static_cast<int>(g_page.fed) : g_page.work == Page::placing ? static_cast<int>(g_page.base) : list[static_cast<std::size_t>(std::min<int>(g_page.choice, static_cast<int>(list.size()) - 1))].value;
    if (const loot::Weapon *w = weapon_there(id)) return gear::picture_of(w->kind, w->level);
    return g_page.place ? gear::kNoPicture : gear::picture_of(static_cast<std::uint8_t>(gear::kFirstKind + gear::family_of(unit_here())), 0);
}

// 0x24ECC0: SET BODYGUARDS, a0 the player. Its loop is turned round: every picture is made by 0x21D330, which comes back to the beginning of this routine
std::uint32_t page(Cpu &c) {
    if (!on()) return 0;
    Page &p = g_page;
    Guest g(c);
    gear::give(c, loot::person(number_of(c.r[4].w[0] & 1)));
    if (!p.open) {
        p = {}, p.open = true, p.player = c.r[4].w[0] & 1, p.back = c.r[31].w[0], p.force = force_of(c, p.player);
        help(c);
    }
    if (std::uint32_t kind = 0, tier = 0; p.still > 5 && gear::picture_wanted(c, p.player, picture_here(c), kind, tier)) {  // it comes from the disc: the game waits in there
        p.still = 0;
        set(c.r[4], p.player), set(c.r[5], kind), set(c.r[6], tier), set(c.r[31], 0x24ECC0);
        return ENTER(0x152F90);
    }
    const std::uint32_t state = g.call(0x21E6B0);
    std::uint32_t how = 0;
    if (ld32(state + 0x1C)) how = 1;
    else if (ld32(state + 0x24)) how = 4;
    else if (!buttons(c)) how = 7;
    if (how) {
        p.open = false;
        if (how == 7) g.arg(0, 0), g.call(0x1B0A00);
        set(c.r[2], how);
        return p.back | kReturn;
    }
    set(c.r[4], p.player), set(c.r[31], 0x24ECC0);
    return ENTER(0x21D330);
}

void page_drawn(Cpu &c) {
    const Page &p = g_page;
    if (!p.open || !on()) return;
    using namespace draw;
    constexpr int kZ = 0xFFC0, kX = 24, kY = 104, kWide = 352, kRight = 392, kRightWide = 228, kHigh = 27, kTall = 6 * 30;
    constexpr int kTroops = kX + 38, kLeader = kX + 182, kLast = kX + kWide - 26, kFoot = kY + kTall + 14, kNames = kRight + 24, kEnd = kRight + kRightWide - 8;  // where the columns begin and end
    constexpr std::uint32_t kPlain = 0x808080, kBright = 0xE0E0E0, kGold = 0x40A0C0, kBlue = 0xC09060, kGrey = 0x484848;
    bars::look();  // (is the place as empty as we think? said once)
    const std::uint32_t mine = kPagePackets + (ld32(kBuffer) & 1) * kPageRoom;
    const int rank = rank_of(c, number_of(p.player)), room = slots(rank);
    const auto list = options(c);
    const int rows = std::min<int>(rows_here(), static_cast<int>(list.size()) - p.top), at_row = p.equipping ? p.line : p.row, high = p.equipping ? 26 : kHigh;
    pieces::window(c, mine, kX, kY, kWide, kTall + 40);
    pieces::window(c, mine + 0x800, kX, kY + kTall + 48, kWide, 62);
    pieces::window(c, mine + 0x1000, kRight, kY, kRightWide, 11 * kLine + 40);
    if (p.equipping) pieces::glow(c, mine + 0x1800, kX + 92, kY + 31 + at_row * high, 246, 24, p.picking ? 0x38 : 0x80);
    else pieces::glow(c, mine + 0x1800, p.column ? kLeader - 10 : kTroops - 10, kY + 31 + at_row * kHigh, p.column ? 158 : 150, 24, p.picking ? 0x38 : 0x80);
    if (p.picking) pieces::glow(c, mine + 0x1900, kRight + 6, kY + 29 + (p.choice - p.top) * kLine, kRightWide - 12, kLine, 0x80);
    const std::uint32_t picture = picture_here(c);
    if (gear::picture_there(p.player, picture)) {
        Guest g(c);
        g.arg(0, p.player), g.call(0x153090);  // into the picture memory, for this picture
    }
    Packet t(mine + 0x1A00);
    if (gear::picture_there(p.player, picture)) sprite(t, ld64(0x362738), {0, 0, 144, 96}, {kRight + 42, kY + 176, 144, 96}, 0x80, kZ, true);
    const auto at_end = [&](const std::string &s, int x, int y, std::uint32_t colour) { text(t, s, x - pieces::width_of(s), y, 300, 0x80, kZ, colour); };
    if (p.equipping) {
        const gear::Kit k = gear::kit(whose(), unit_here());
        line(t, kUnits[unit_here()].name, kX + 14, kY + 8, 200, 0x80, kZ, kGold);
        at_end("Level " + std::to_string(k.level()), kLast, kY + 8, kPlain);
        const auto all = lines();
        for (std::size_t n = 0; n < all.size(); ++n) {
            const int i = all[n], y = kY + 34 + static_cast<int>(n) * high;
            const bool there_is = i <= k.places(), here_now = static_cast<int>(n) == p.line && !p.picking;
            text(t, i > 0 ? "Item " + std::to_string(i) : i ? "Leader" : "Weapon", kX + 14, y, 80, 0x80, kZ, there_is ? kGold : kGrey);
            if (!there_is) {
                text(t, "From level " + std::to_string((i - 1) * 5) + " on", kX + 104, y, 220, 0x80, kZ, kGrey);
                continue;
            }
            const loot::Weapon *w = nullptr;
            if (i == 0) w = gear::arm(k.arm);
            for (const loot::Weapon &o : loot::all())
                if (i < 0 && o.id && o.id == p.force[static_cast<std::size_t>(p.row)].arm) w = &o;
            const int kind = i > 0 ? k.item[static_cast<std::size_t>(i - 1)] - 1 : -1;
            const bool o = kind >= 0 && gear::best(kind) >= 0;
            line(t, w ? i ? loot::weapon_name(c, *w) : gear::name(c, *w) : o ? loot::bonus_name(c, {static_cast<std::uint8_t>(kind), 0}) : i > 0 ? "None" : "Plain", kX + 104, y, kLast - kX - 104 - 48, 0x80, kZ, here_now ? kBright : w && w->level >= 9 ? kBlue : w || o ? kPlain : kGrey);
            if (w || o) at_end("Lv" + std::to_string((w ? static_cast<int>(w->level) : gear::best(kind)) + 1), kLast, y, here_now ? kBright : kPlain);
        }
    } else {
        const std::string dyed = std::string("Color: ") + kDyes[p.force[0].dye % std::size(kDyes)];
        field(t, {kX + 12, kFoot - 4, kLast - kX - 12, 1}, 0x404040, 0x80, kZ);
        line(t, dyed, kX + 14, kFoot, 150, 0x80, kZ, kGold);
        text(t, "Troops", kTroops, kY + 8, 140, 0x80, kZ, kGold), text(t, "Leader", kLeader, kY + 8, 100, 0x80, kZ, kGold);
        at_end("Leader points " + std::to_string(spent(true)) + " / " + std::to_string(points(c)), kLast, kFoot, kPlain);
        for (int i = 0; i < kSlots; ++i) {
            const int y = kY + 34 + i * kHigh;
            text(t, std::to_string(i + 1), kX + 14, y, 20, 0x80, kZ, i < room ? kGold : kGrey);
            if (i >= room) {
                text(t, (kSlotRank[i] >= 16 ? "At " : "From ") + rank_name(kSlotRank[i]), kTroops, y, 270, 0x80, kZ, kGrey);
                continue;
            }
            const Slot &s = p.force[static_cast<std::size_t>(i)];
            const bool here_now = i == p.row && !p.picking;
            line(t, kUnits[s.unit].name, kTroops, y, kLeader - kTroops - 10, 0x80, kZ, here_now && !p.column ? kBright : kPlain);
            line(t, officer_name(s.officer), kLeader, y, kLast - kLeader, 0x80, kZ, here_now && p.column ? kBright : s.officer ? kPlain : kGrey);
        }
    }
    text(t, p.work ? p.work == Page::feeding ? "Give up" : p.work == Page::passing ? "Pass on" : "Replace" : p.equipping ? p.place > 0 ? "Items" : p.place ? "Weapons" : gear::family_name(gear::family_of(unit_here())) : p.column ? "Leader" : "Troops", kRight + 16, kY + 8, 130, 0x80, kZ, kGold);
    at_end(std::to_string(p.choice + 1) + " / " + std::to_string(list.size()), kEnd, kY + 8, kGrey);
    for (int i = 0; i < rows; ++i) {
        const Option &o = list[static_cast<std::size_t>(p.top + i)];
        const int y = kY + 32 + i * kLine;
        std::uint32_t colour = !o.allowed ? kGrey : p.picking && p.top + i == p.choice ? kBright : kPlain;
        std::string what, much;
        if (p.work >= Page::passing) {
            const loot::Weapon *w = gear::arm(p.work == Page::passing ? p.fed : p.base);
            if (!w) continue;
            what = loot::bonus_name(c, w->bonus[o.value]), much = "Lv" + std::to_string(w->bonus[o.value].level + 1);
        } else if (p.equipping && o.value) {
            const loot::Weapon *w = p.place > 0 ? nullptr : weapon_there(o.value);
            const int kind = p.place > 0 ? o.value - 1 : -1, level = w ? w->level : kind >= 0 ? gear::best(kind) : -1;
            what = w ? p.place ? loot::weapon_name(c, *w) : gear::name(c, *w) : loot::bonus_name(c, {static_cast<std::uint8_t>(std::max(kind, 0)), 0}), much = level >= 0 ? "Lv" + std::to_string(level + 1) : "";
            if (w && w->level >= 9 && colour == kPlain) colour = kBlue;
            if (!p.work && o.value == value_now()) text(t, "E", kRight + 9, y, 20, 0x80, kZ, kGold);
            else if (w ? w->is_new != 0 : kind >= 0 && gear::is_new(kind)) text(t, "!", kRight + 13, y, 20, 0x80, kZ, kBlue);
        } else if (p.equipping) what = p.place > 0 ? "None" : "Plain";
        else if (p.column) what = officer_name(o.value), much = o.value ? std::to_string(cost_of(o.value)) : "";
        else what = kUnits[o.value].name;
        line(t, what, kNames, y, kEnd - kNames - (much.empty() ? 0 : pieces::width_of(much) + 8), 0x80, kZ, colour);
        if (!much.empty()) at_end(much, kEnd, y, colour);
    }
    const std::string words = about(c, list[static_cast<std::size_t>(p.choice)]);
    text(t, words, kX + 16, kY + kTall + (std::count(words.begin(), words.end(), '\n') > 1 ? 46 : 57), kWide - 30, 0x80, kZ, kPlain);  // three lines just fit
    pieces::put(c, t.start, t.close());
    if (t.at > mine + kPageQuestion) std::fprintf(stderr, "[force] no room for the page: %u\n", t.at - mine);
    if (!p.asking) return;
    const loot::Weapon *base = gear::arm(p.base), *fed = gear::arm(p.fed);
    if (!base || !fed) return;
    std::string what = gear::name(c, *base) + "\n";
    if (!p.work) what += "is thrown away for good.";
    else {
        const loot::Weapon w = gear::joined(*base, *fed, p.from, p.to);
        if (!loot::bonus_count(*fed)) what += "Power +" + std::to_string(gear::power(*base)) + " > +" + std::to_string(gear::power(w));
        else {
            const loot::Bonus &now = base->bonus[p.to], &then = w.bonus[p.to];
            if (now.kind == then.kind) what += loot::bonus_name(c, now) + "  Lv" + std::to_string(now.level + 1) + " > Lv" + std::to_string(then.level + 1);
            else if (now.kind < loot::kNoBonus) what += loot::bonus_name(c, now) + " > " + loot::bonus_name(c, then);
            else what += loot::bonus_name(c, then) + "  Lv" + std::to_string(then.level + 1);
        }
        what += "\n" + gear::name(c, *fed) + " is given up.";
    }
    const int x = kX + 10, y = 180, wide = 326, tall = p.work ? 108 : 80;
    pieces::window(c, mine + kPageQuestion, x, y, wide, tall);
    pieces::window(c, mine + kPageQuestion + 0x800, x, y, wide, tall);
    Packet q(mine + kPageQuestion + 0x1000);
    text(q, what, x + 14, y + 18, wide - 24, 0x80, kZ);
    pieces::put(c, q.start, q.close());
}

// 0x1A2820: one of the first bodyguards says something ("too far out" and four more), with a name and a face of theirs. With a force of one's own they are not there
std::uint32_t guard_speaks(Cpu &c) {
    if (!on() || g_mine.empty()) return 0;
    std::fprintf(stderr, "[force] %llu: line %u of the first bodyguards is left out\n", static_cast<unsigned long long>(frame_count()), ld8(c.r[4].w[0] + 1));
    return c.r[31].w[0] | kReturn;
}
// 0x1A2AF0: news of the battle. The fifth is the loss of a bodyguard
std::uint32_t news(Cpu &c) {
    if (!on() || g_mine.empty() || ld8(c.r[4].w[0] + 1) >> 2 != 4) return 0;
    std::fprintf(stderr, "[force] %llu: the loss of a first bodyguard is left out\n", static_cast<unsigned long long>(frame_count()));
    return c.r[31].w[0] | kReturn;
}

bool help_text(Cpu &c) {
    if (!g_page.open) return false;
    const bool arms = g_page.equipping && g_page.place == 0;
    const char *s = g_page.asking ? g_page.work ? "\x1bMACombine  \x1bMBBack" : "\x1bMADiscard  \x1bMBBack" : g_page.work == Page::feeding ? "\x1bMGSelect  \x1bMAGive up  \x1bMBBack" : g_page.picking && arms && !g_page.work ? "\x1bMGSelect  \x1bMAEquip  \x1bMDCombine  \x1bMJDiscard  \x1bMBBack" : g_page.picking ? "\x1bMGSelect  \x1bMAEnter  \x1bMBBack" : g_page.equipping ? "\x1bMGSelect  \x1bMAChange  \x1bMBBack" : !gear::on() ? "\x1bMGSelect  \x1bMAChange  \x1bMCColor  \x1bMBBack" : "\x1bMGSelect  \x1bMAChange  \x1bMDEquip  \x1bMCColor  \x1bMBBack";
    std::uint32_t i = 0;
    for (; s[i]; ++i) st8(kText + i, static_cast<std::uint8_t>(s[i]));
    st8(kText + i, 0);
    set(c.r[7], kText);
    return true;
}

const char *unit_name(int unit) { return kUnits[unit].name; }
void forget() { undye(), loot::give_back(), g_leaders.clear(), g_mine.clear(), g_again = 0, g_page = {}, gear::forget(), empires::forget(); }

namespace inside {
void begin(bool manual) { g_mine.clear(), g_taken = {}, g_taken.on = manual ? 3 : 1, gear::undress(); }
void add(std::uint32_t squad, std::uint8_t row, int unit, std::uint32_t who, std::uint32_t leader) {
    Mine m;
    m.squad = squad, m.row = row, m.unit = unit, m.who = who, m.leader = leader;
    g_mine.push_back(m);
}
std::size_t many() { return g_mine.size(); }
}  // namespace inside

}  // namespace dw4ce::force
