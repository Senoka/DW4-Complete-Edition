// BODYGUARD FORCE in Empires (SLUS_209.38): up to six squads that are the player's own, as in Xtreme Legends (dw4ce_force.cpp has what they do in a battle, for both games).
//
// Empires has no bodyguards. What an officer brings along are the squads of his army: they hold a base or go to one, and the player's two stay at home with the main camp. So nothing is taken
// away for the force: its squads come on top, stay with the player and take his orders, and the men who fall do not count as troops of the army.
//
// A battle of the campaign is made from the same two tables as in Xtreme Legends: squads (16 bytes each) and plans (12). Here the table of the squads has all 255 rows from the start, and of side
// 0 those from 219 on are never used. Ours are 230 to 235. Of the plans there are 34, all in use: they are copied to memory of ours, with six more behind them.
//
//   0x1452D0  the tables are there. In an interrupted battle that goes on our rows have come back from the card, but not their plans: they wait until
//   0x145300  the commanders have been made: here our rows are put in
//   0x1413E0  the list of each commander's squads, by which the computer sends them to bases: ours are taken off it
//   0x140400  which soldiers a squad has, in the colours of the army it belongs to: ours have those of their plan
//
// The game saves of every row three bytes, used or not. In two of them, of eight rows that nobody has, stands what an interrupted battle was begun with: so it goes along with each of the three
// campaigns of a card, and no file of ours can be out of step with it.
//
// How many squads, and which, goes by the officer's merit: in this campaign, as the weapon he has does (ten steps of 3,000). What they have learned stays with him (<card>.empgear), and so does
// the choice (<card>.empforce). Weapons and items of their own they have none: those come from WEAPON LOOT, which Empires does not have.
#include "dw4ce_force_where.hpp"
#include "dw4ce_swguards.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_gear.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_loot.hpp"

#include "../runtime/src/gs/gif.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce::force {

using namespace ps2;

#define ENTER(address) address##u

namespace {
constexpr std::uint32_t kMine = own::kForce.at, kMyPlans = kMine + 0x1400, kOrder = kMine + 0x1F00, kLine = kMine + 0x2F00, kText = kMine + 0x3000, kPackets = kMine + 0x4000, kPacketRoom = 0x6000;  // the word in the briefing, the order in the battle
constexpr std::uint32_t kPagePackets = own::kBars.at, kPageRoom = 0x14000;  // each letter takes 144 bytes: where the life bars have theirs, there are none before a battle
static_assert(kPackets + 2 * kPacketRoom <= own::kForce.end && kPagePackets + 2 * kPageRoom <= own::kBars.end);
}  // namespace

const Where kEmpiresWhere{
    .state_given = 0x161840, .step = 0x1576B0, .goes_along = 0x157020, .target_now = 0x157240, .target_given = 0x157220, .to_point = 0x1610B0, .players_squad = 0x2169A0, .can_stand = 0x163EE0, .in_the_way = 0x134150,
    .next_cell = 0x165070, .walks_to = 0x169DC0, .does = 0x169EB0, .lies = 0x169AA0, .place = 0x169E10, .cell_of = 0x169D80, .seen = 0x1630F0, .enemy_near = 0x202040, .looks_round = 0x2007D0,
    .large_cell = 0x169D90, .small_cell = 0x169D70, .duel_between = 0x221610, .duel_thought = 0x221880, .able_now = 0x3C7F94, .duel_able = 0x383F70, .there = 0x3C8118, .order = kOrder, .may_enter = 0,
    .archers = ENTER(0x16D178),
};

namespace empires {

namespace {

constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kMode = 0x4D7F64, kCampaign = 4, kFlags = 0x3C8130, kDemo = 0x10, kGoesOn = 0x3C813C, kHowItEnds = 0x4D7F48;  // the flags of the end: 1 the player has fallen, 4 a victory, 8 a defeat, 0x10 the time is up
constexpr std::uint32_t kPlayer = 0x4D7EE0, kNumber = kPlayer + 0x14, kSide = kPlayer + 0x1F, kHisRow = kPlayer + 0x20, kItems = kPlayer + 0x24, kItemPlaces = 8;
constexpr std::uint32_t kRows = 0x3C8110, kPlans = 0x3C8100, kRowSize = 16, kPlanSize = 12, kGamePlans = 34, kCommanders = 0x4D7B90, kCommander = 42, kSideSize = 420, kLists = 0x4D7920;
constexpr std::uint32_t kOfficers = 0x6A1920, kOfficerSize = 16, kRecords = 0x3C80F4, kRecordSize = 26, kBodies = 75, kStyles = 68;
constexpr std::uint32_t kNotThere = 0xFF, kMost = 6, kFirst = 230, kNote = 240, kNotes = 8;
constexpr std::uint32_t kBlocks = 321, kBlock = 27;  // the soldiers' records: eight blocks, one for each colour, then the Nanman and the Yellow Turbans
constexpr std::uint8_t kManual = 26;

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t row_at(std::uint32_t side, std::uint32_t row) { return ld32(kRows + side * 4) + row * kRowSize; }
std::uint32_t plan_at(std::uint32_t side, std::uint32_t plan) { return ld32(kPlans + side * 4) + plan * kPlanSize; }
std::uint32_t commander_at(std::uint32_t side, std::uint32_t n) { return kCommanders + side * kSideSize + n * kCommander; }
std::uint32_t player() { return ld16(kNumber); }

// ---------------------------------------------------------------- the soldiers

enum Need : std::uint32_t { none = 0, turbans = 1, nanman = 2, sun = 4, yue = 8 };
struct Unit {
    const char *name;
    std::uint16_t leader, soldier;  // below 27: of the army's own block
    int kind, life, rank;
    std::uint32_t need;
    const char *how;
};
// In the order of gear::kUnits, as in Xtreme Legends. Lady Guards and Amazons are archers here, and the sorcerers are women: those the game itself has
constexpr Unit kUnits[] = {
    {"Swordsmen", 7, 3, 1, 200, 0, none, ""},
    {"Spearmen", 8, 4, 1, 200, 1, none, ""},
    {"Archers", 15, 14, 2, 200, 2, none, ""},
    {"Pikemen", 9, 5, 1, 210, 4, none, ""},
    {"Crossbowmen", 17, 16, 3, 200, 6, none, ""},
    {"Bombadiers", 6, 6, 1, 220, 8, none, ""},
    {"Imperial Guards", 12, 10, 1, 240, 10, none, ""},
    {"Elite Pikemen", 13, 11, 1, 250, 12, none, ""},
    {"Lady Archers", 527, 526, 3, 220, 0, sun, "Sun Shang Xiang has\nto serve you."},
    {"Yellow Turbans", 517, 513, 1, 200, 0, turbans, "Win a battle in which\nYellow Turbans fight."},
    {"Sorceresses", 22, 21, 1, 230, 4, turbans, "Win a battle with Yellow\nTurbans in it. Merit 6,000."},
    {"Nanman Warriors", 491, 490, 1, 220, 0, nanman, "Win a battle in which\nthe Nanman fight."},
    {"Amazon Archers", 498, 497, 2, 220, 2, nanman, "Win a battle with Nanman\nin it. Merit 3,000."},
    {"Juggernaut", 312, 312, 7, 400, 0, yue, "Yue Ying has\nto serve you."},
    // those of Samurai Warriors, with its disc only (dw4ce_swguards.cpp)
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
constexpr int kUnitCount = static_cast<int>(std::size(kUnits)), kOfDw4 = 14;
bool there_is(int unit) { return unit < kOfDw4 || swguards::here(); }
static_assert(kUnitCount <= gear::kUnits);

// Merit for each of the ranks that Xtreme Legends' force goes by (0 to 16). An officer's weapon here has a level for every 3,000, up to 30,000
constexpr int kMerit[17] = {0, 1500, 3000, 4500, 6000, 7500, 9000, 11000, 13000, 15000, 17000, 19000, 21000, 23000, 25500, 28000, 30000};
constexpr int kSlotRank[kMost] = {0, 2, 5, 8, 12, 16};
constexpr int points_at(int rank) { return 1 + rank * 9 / 16; }

// Who leads a squad: 0 one of its own, 1 to kUnnamed one from the army's block, from kFamous on one of the 42 characters
constexpr int kFamous = 0x40, kCharacters = 42;
constexpr struct {
    const char *name;
    std::uint16_t record;
} kLeaders[] = {{"Major (Sword)", 7}, {"Major (Spear)", 8}, {"Lt. General (Sword)", 0}, {"Lt. General (Pike)", 1}, {"Strategist", 2}};
constexpr int kUnnamed = static_cast<int>(std::size(kLeaders));
static_assert(swguards::kFirstLeader == kFamous + kCharacters);
constexpr bool once_only(int leader) { return swguards::samurai(leader) ? swguards::named(leader) : leader >= kFamous; }
constexpr int cost_of(int leader) { return swguards::samurai(leader) ? swguards::kLeaders[leader - swguards::kFirstLeader].cost : !leader ? 0 : leader >= kFamous ? 5 : leader <= 2 ? 1 : 3; }

struct Slot {
    std::uint8_t unit = 0xFF, leader = 0;
};
struct Choice {  // 16 bytes, in the file and in an interrupted battle
    std::uint8_t mark = 0xB6, version = 1, dye = 0, manual = 0;
    std::array<Slot, kMost> slot{};
};
static_assert(sizeof(Choice) == kNotes * 2);
constexpr const char *kDyes[] = {"Army", "Blue", "Red", "Green", "Purple", "Gray", "Yellow"};

// ---------------------------------------------------------------- the file

std::map<std::uint32_t, Choice> g_all;  // by who he is
std::uint32_t g_won = 0;                // turbans and nanman: such a battle was won
std::string g_file;
std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".empforce"; }
struct Header {
    char mark[4] = {'D', 'W', '4', 'E'};
    std::uint32_t version = 1, people = 0, won = 0;
};
void load() {
    if (g_file == path() && !g_file.empty()) return;
    g_file = path(), g_all.clear(), g_won = 0;
    std::FILE *f = g_file.empty() ? nullptr : (files::settle(), os::open(g_file, "rb"));
    if (!f) return;
    Header h;
    if (std::fread(&h, sizeof h, 1, f) == 1 && !std::memcmp(h.mark, "DW4E", 4) && h.version == 1 && h.people <= 10000) {
        g_won = h.won;
        std::uint32_t who = 0;
        Choice c;
        for (std::uint32_t i = 0; i < h.people && std::fread(&who, sizeof who, 1, f) == 1 && std::fread(&c, sizeof c, 1, f) == 1; ++i) g_all[who] = c;
    }
    std::fclose(f);
}
void save() {
    if (path().empty()) return;
    Header h;
    h.people = static_cast<std::uint32_t>(g_all.size()), h.won = g_won;
    std::vector<std::uint8_t> file(sizeof h + g_all.size() * (4 + sizeof(Choice)));
    std::uint8_t *to = file.data();
    std::memcpy(to, &h, sizeof h), to += sizeof h;
    for (const auto &[who, c] : g_all) std::memcpy(to, &who, 4), std::memcpy(to + 4, &c, sizeof c), to += 4 + sizeof c;
    files::keep(path(), std::move(file));
}
// Who somebody is, whatever his number: the four created ones go by their file, as in loot::person
std::uint32_t person(std::uint32_t number) { return number < 42 ? number + 1 : number < 46 ? 0x10000 + edited::file_at(number - 42) : 0x20000 + number; }

// ---------------------------------------------------------------- who may have what

std::uint32_t officer_at(std::uint32_t number) { return ld32(kOfficers) + number * kOfficerSize; }
int merit() {
    static const char *fixed = std::getenv("DW4_FORCE_MERIT");  // tests
    return fixed ? std::atoi(fixed) : static_cast<int>(ld16(officer_at(player()) + 4));
}
int rank() { return static_cast<int>(std::upper_bound(std::begin(kMerit), std::end(kMerit), merit()) - std::begin(kMerit)) - 1; }
std::uint32_t force_of(std::uint32_t number) { return ld32(officer_at(number) + 12) >> 7 & 31; }
// Does he serve in the player's own force in this campaign?
bool serves(std::uint32_t number) { return (ld32(officer_at(number) + 12) >> 4 & 7) == 2 && force_of(number) == force_of(player()); }
std::uint32_t done() {
    load();
    static const bool all = std::getenv("DW4_FORCE_DEEDS") != nullptr;
    return all ? 0xFFu : g_won | (serves(13) ? sun : 0u) | (serves(41) ? yue : 0u);
}
bool may_have(int unit, int rank, std::uint32_t what) { return there_is(unit) && rank >= kUnits[unit].rank && (!kUnits[unit].need || what & kUnits[unit].need); }
int slots(int rank) { return static_cast<int>(std::count_if(std::begin(kSlotRank), std::end(kSlotRank), [&](int r) { return rank >= r; })); }
// Is he one of the officers of this battle, on whichever side?
bool in_battle(std::uint32_t record) {
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0; i < 9; ++i)
            if (const std::uint32_t plan = ld8(row_at(side, i)); plan < kGamePlans && ld16(plan_at(side, plan) + 2) == record) return true;
    return false;
}
// The campaign knows where everybody is, so one of the 42 leads a squad only when he serves the player and stays at home
bool may_lead(int leader) {
    if (leader <= kUnnamed) return true;
    if (swguards::samurai(leader)) {  // and one of the 19 as well: they are officers of the campaign here (dw4ce_empires_samurai.cpp)
        const std::uint32_t man = swguards::kLeaders[leader - swguards::kFirstLeader].man, number = dw5::kEmpiresRecord + man - swguards::first_famous;
        static const bool any = std::getenv("DW4_FORCE_DEEDS") != nullptr;
        return swguards::here() && (man < swguards::first_famous || (number != player() && !in_battle(number) && (any || serves(number))));
    }
    const auto who = static_cast<std::uint32_t>(leader - kFamous);
    static const bool anybody = std::getenv("DW4_FORCE_DEEDS") != nullptr;
    return leader >= kFamous && who < kCharacters && who != player() && !in_battle(who) && (anybody || serves(who));
}

// What he takes along, as far as he may have it. Whoever never chose has swordsmen
Choice choice() {
    load();
    const int r = rank(), room = slots(r);
    Choice c;
    if (static const char *test = std::getenv("DW4_FORCE_TEST"); test) {  // <unit>:<leader>,...
        const char *at = test;
        for (Slot &s : c.slot) {
            int unit = 0, leader = 0, used = 0;
            if (std::sscanf(at, "%d:%d%n", &unit, &leader, &used) < 2) break;
            s = {static_cast<std::uint8_t>(unit), static_cast<std::uint8_t>(leader)}, at += used;
            if (*at++ != ',') break;
        }
        return c;
    }
    if (const auto it = g_all.find(person(player())); it != g_all.end()) c = it->second;
    const std::uint32_t what = done();
    int points = points_at(r);
    for (int i = 0; i < static_cast<int>(kMost); ++i) {
        Slot &s = c.slot[static_cast<std::size_t>(i)];
        if (i >= room) {
            s = {};
            continue;
        }
        if (s.unit >= kUnitCount || !may_have(s.unit, r, what)) s.unit = 0;
        if (cost_of(s.leader) > points || !may_lead(s.leader)) s.leader = 0;
        for (int k = 0; k < i; ++k)
            if (once_only(s.leader) && c.slot[static_cast<std::size_t>(k)].leader == s.leader) s.leader = 0;
        points -= cost_of(s.leader);
    }
    return c;
}
int g_again = 0;  // the battle is set up for the second time, behind the briefing
std::array<std::uint8_t, kItemPlaces> g_worn{};  // and what he had put on there: the game takes everything off while it sets a battle up

bool has_manual() {
    static const bool test = std::getenv("DW4_MANUAL") != nullptr;
    bool has = test;
    for (std::uint32_t i = 0; i < kItemPlaces; ++i) has = has || (g_again ? g_worn[i] : ld8(kItems + i)) == kManual;
    return has;
}

// ---------------------------------------------------------------- the battle

Choice g_wanted;  // what it was set up with, as the player has chosen it
bool g_waits = false;  // an interrupted battle goes on, and had squads
bool g_brief = false;  // the briefing is there, with our entry in it

// What is kept with the battle itself: two bytes of each of eight rows nobody has
Choice note_read() {
    std::array<std::uint8_t, sizeof(Choice)> b{};
    for (std::uint32_t i = 0; i < kNotes; ++i) b[i * 2] = static_cast<std::uint8_t>(ld8(row_at(0, kNote + i) + 10)), b[i * 2 + 1] = static_cast<std::uint8_t>(ld8(row_at(0, kNote + i) + 14));
    Choice c;
    std::memcpy(&c, b.data(), sizeof c);
    return c;
}
void note_write(const Choice &c) {
    std::array<std::uint8_t, sizeof(Choice)> b{};
    std::memcpy(b.data(), &c, sizeof c);
    for (std::uint32_t i = 0; i < kNotes; ++i) st8(row_at(0, kNote + i) + 10, b[i * 2]), st8(row_at(0, kNote + i) + 14, b[i * 2 + 1]);
}
bool noted(const Choice &c) { return c.mark == Choice{}.mark && c.version == Choice{}.version; }

std::uint32_t record_for(std::uint32_t which, std::uint32_t block) { return which >= 3000 ? swguards::record(which - 3000, block) : which < kBlock ? kBlocks + block * kBlock + which : which; }

// How strong the ordinary squads of this battle are: the middle one of those who are in it on either side, its life and its level. There are four kinds of them, by how many men an army has (the
// plans 14 to 17). All the rest the game works out by itself, for ours as for everybody: the size of the realm and the difficulty come on top
struct Usual {
    int life = 160, level = 0;
};
Usual usual() {
    std::vector<int> life, level;
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 10; i < 219; ++i)
            if (const std::uint32_t plan = ld8(row_at(side, i)); plan >= 14 && plan <= 17) life.push_back(static_cast<int>(ld16(plan_at(side, plan)))), level.push_back(static_cast<int>(ld8(plan_at(side, plan) + 9)));
    if (life.empty()) return {};
    std::sort(life.begin(), life.end()), std::sort(level.begin(), level.end());
    return {life[life.size() / 2], level[level.size() / 2]};
}

// The game has room for 34 kinds of bodies and 44 of moves in one battle (0x5DFD70, 0x5DFD40) and leaves out whoever comes later. A squad that would be too much has the army's swordsmen instead
struct Kinds {
    std::array<bool, 256> body{}, style{};
    int bodies = 0, styles = 0;
    void take(std::uint32_t record) {
        const std::uint32_t at = ld32(kRecords) + record * kRecordSize, b = ld8(at + 4), s = ld8(at + 6);
        if (!std::exchange(body[b], true)) ++bodies;
        if (!std::exchange(style[s], true)) ++styles;
    }
    bool room() const { return bodies <= 31 && styles <= 41; }  // the players have places of their own, and UNIQUE OFFICERS may bring moves along
};

bool rows_ours(std::uint32_t side, std::uint32_t row) { return side == 0 && row >= kFirst && row < kFirst + kMost && ld32(kPlans) == kMyPlans && ld8(row_at(0, row)) >= kGamePlans && ld8(row_at(0, row)) < kGamePlans + kMost; }

// Our own list of them, which a saved state does not hold
void known(const Choice &c) {
    inside::begin(c.manual);
    std::uint32_t k = 0;
    for (std::uint32_t i = 0; i < kMost; ++i) {
        const Slot &s = c.slot[i];
        if (s.unit >= kUnitCount) continue;
        const std::uint32_t row = kFirst + k++, squad = here().squads + row * kSquadSize;
        if (!rows_ours(0, row)) continue;
        gear::dress(squad, person(player()), s.unit, c.manual);
        inside::add(squad, static_cast<std::uint8_t>(row), s.unit, person(player()), s.leader ? ld16(plan_at(0, ld8(row_at(0, row))) + 2) : 0xFFFF);
    }
}

void make_rows(const Cpu &c, Choice take) {
    g_wanted = take;
    inside::begin(take.manual);
    const std::uint32_t his = ld8(kHisRow), his_row = row_at(0, his);
    std::uint32_t own_block = ld8(commander_at(0, his) + 1);
    if (ld32(kGoesOn)) {  // there the commanders get their colours later (0x1417B0), by this same question
        for (const std::uint32_t who : {his, 0u}) {
            Guest ask(c);
            ask.arg(0, 0), ask.arg(1, who);
            if ((own_block = ask.call(0x13E2D0)) < 8) break;
        }
        own_block = own_block < 8 ? own_block : 4;
    }
    const std::uint32_t block = take.dye && take.dye <= 6 ? take.dye - 1u : own_block;
    for (std::uint32_t i = 0; i < kGamePlans * kPlanSize; i += 4) st32(kMyPlans + i, ld32(plan_at(0, 0) + i));
    st32(kPlans, kMyPlans);
    const Usual ordinary = usual();
    Kinds kinds;
    swguards::battle();
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0; i < 219; ++i)
            if (const std::uint32_t plan = ld8(row_at(side, i)); plan < kGamePlans) kinds.take(ld16(plan_at(side, plan) + 2)), kinds.take(ld16(plan_at(side, plan) + 4));
    Guest g(c);
    const int realm = (static_cast<int>(g.call(0x3448B0)) - 1) * 100 / 24;  // the game adds that to the life of every squad but the player himself
    std::fprintf(stderr, "[force] %llu: an ordinary squad of this battle: life %d, level %d; %d kinds of bodies, %d of moves\n", static_cast<unsigned long long>(frame_count()), ordinary.life + realm, ordinary.level, kinds.bodies, kinds.styles);
    std::uint32_t k = 0;
    for (Slot &s : take.slot) {
        if (s.unit >= kUnitCount) continue;
        if (!there_is(s.unit)) s.unit = 0;  // saved with the disc of Samurai Warriors, goes on without it
        if (swguards::samurai(s.leader) && !swguards::here()) s.leader = 0;
        Kinds with = kinds;
        const Unit *u = &kUnits[s.unit];
        const auto leader_record = [&] { return swguards::samurai(s.leader) ? swguards::record(swguards::kLeaders[s.leader - swguards::kFirstLeader].man, block) : s.leader >= kFamous ? static_cast<std::uint32_t>(s.leader - kFamous) : s.leader ? record_for(kLeaders[s.leader - 1].record, block) : record_for(u->leader, block); };
        with.take(leader_record()), with.take(record_for(u->soldier, block));
        if (!with.room()) {
            std::fprintf(stderr, "[force] no room for %s in this battle: %d kinds of bodies, %d of moves\n", u->name, with.bodies, with.styles);
            s = {0, 0}, u = &kUnits[0];
        } else kinds = with;
        const std::uint32_t row = kFirst + k, plan = kGamePlans + k, q = row_at(0, row), d = kMyPlans + plan * kPlanSize, leader = leader_record(), soldier = record_for(u->soldier, block), squad = here().squads + row * kSquadSize;
        for (std::uint32_t i = 0; i < kRowSize; i += 4) st32(q + i, ld32(his_row + i));
        st8(q, static_cast<std::uint8_t>(plan));
        for (std::uint32_t i = 6; i < 10; ++i) st8(q + i, 0);
        st8(q + 10, static_cast<std::uint8_t>(his)), st8(q + 11, 3), st8(q + 12, 0), st8(q + 13, static_cast<std::uint8_t>(his));
        gear::dress(squad, person(player()), s.unit, take.manual);
        inside::add(squad, static_cast<std::uint8_t>(row), s.unit, person(player()), s.leader ? leader : 0xFFFF);
        const int plain = ordinary.life + u->life - 200, life = plain + gear::by_level(squad, plain + realm);
        const int by_size = settings().squad >= 20 ? 3 : settings().squad >= 10 ? 2 : 1;
        const int people = u->soldier == 3000 + swguards::giant ? 3 * by_size : u->kind != 7 ? 5 : (settings().squad >= 20 ? 3 : settings().squad >= 10 ? 2 : 1) + (s.leader ? 1 : 0);
        st16(d, static_cast<std::uint16_t>(life)), st16(d + 2, static_cast<std::uint16_t>(leader)), st16(d + 4, static_cast<std::uint16_t>(soldier));
        st8(d + 6, static_cast<std::uint8_t>(people)), st8(d + 7, 6), st8(d + 8, static_cast<std::uint8_t>(u->kind)), st8(d + 9, static_cast<std::uint8_t>(ordinary.level)), st8(d + 10, 0), st8(d + 11, static_cast<std::uint8_t>(ld8(plan_at(0, 14) + 11)));
        std::fprintf(stderr, "[force] %llu: squad %u: %s (record %u under %u), colour %u, life %d\n", static_cast<unsigned long long>(frame_count()), row, u->name, soldier, leader, block, life);
        ++k;
    }
    for (std::uint32_t i = k; i < kMost; ++i) st8(row_at(0, kFirst + i), kNotThere);
    note_write(take);
}

}  // namespace

bool on() { return running() == Game::Empires && complete_edition() && settings().empires_force; }

// 0x1452D0, the tables have just been laid down (0x13E870)
std::uint32_t tables_there(Cpu &) {
    inside::begin(false), g_waits = false;
    if (!on() || ld32(kMode) != kCampaign || ld32(kFlags) & kDemo) return 0;
    if (static bool looked = false; !looked) {  // once: is our piece of the memory as empty as we think?
        looked = true;
        std::uint32_t used = 0;
        for (std::uint32_t i = own::kForce.at; i < own::kForce.end; i += 4) used += ld32(i) != 0;
        std::fprintf(stderr, used ? "[memory] the place of the player's squads was NOT empty: %u words\n" : "[force] their place in memory was empty\n", used);
    }
    st8(kOrder, 0);
    g_waits = ld32(kGoesOn) && noted(note_read());
    for (std::uint32_t i = kFirst; i < kFirst + kMost; ++i) st8(row_at(0, i), kNotThere);
    return 0;
}

// 0x145300: the commanders are there, and with them the colours of the army. From here on the game makes everything from the rows
std::uint32_t commanders_there(Cpu &c) {
    if (!on() || ld32(kMode) != kCampaign || ld32(kFlags) & kDemo) return 0;
    if (ld32(kGoesOn) && !g_waits) return 0;  // it began without them
    if (!(ld32(where().there) & 1) || ld8(kSide) != 0 || ld8(kHisRow) > 8 || ld8(row_at(0, ld8(kHisRow))) >= kGamePlans) {
        std::fprintf(stderr, "[force] the player has no row in this battle\n");
        return 0;
    }
    Choice take;
    if (g_waits) take = note_read();
    else take = choice(), take.manual = has_manual();
    if (take.manual) std::fprintf(stderr, "[force] the player has the Bodyguard Manual\n");
    make_rows(c, take);
    return 0;
}

// 0x257F84, s0 an interrupted battle that is being written down; the three bytes of every row are in it (0x13EB90, from +0x5F0 on). Ours are taken out again, the note stays: a version without
// this file would look for their plans behind the table, and find those of the enemy's officers
std::uint32_t written(Cpu &c) {
    for (std::uint32_t i = kFirst; i < kFirst + kMost; ++i)
        if (rows_ours(0, i)) st8(c.r[16].w[0] + 0x5F0 + i * 3, kNotThere);
    return 0;
}

// 0x1416A0, the end of 0x1413E0: for each commander how many squads he has, and which. By that the computer sends them to bases and lets them retreat. Ours go with the player
std::uint32_t groups_made(Cpu &) {
    if (ld32(kMode) != kCampaign || ld32(kPlans) != kMyPlans) return 0;
    const std::uint32_t list = ld32(kLists + ld8(kHisRow) * 4);
    if (list < kLists || list >= kCommanders) return 0;
    std::uint32_t n = ld8(list);
    while (n && ld8(list + n) >= kFirst && ld8(list + n) < kFirst + kMost) --n;
    st8(list, static_cast<std::uint8_t>(n));
    return 0;
}

// 0x140400 and 0x1404E0 (side, row, commander): the record of a squad's soldiers, and of who leads it, in the colours of that army. Ours may have others
std::uint32_t soldier_of(Cpu &c) {
    if (!rows_ours(c.r[4].w[0], c.r[5].w[0])) return 0;
    set(c.r[2], ld16(plan_at(0, ld8(row_at(0, c.r[5].w[0]))) + 4));
    return c.r[31].w[0] | kReturn;
}
std::uint32_t leader_of(Cpu &c) {
    if (!rows_ours(c.r[4].w[0], c.r[5].w[0])) return 0;
    set(c.r[2], ld16(plan_at(0, ld8(row_at(0, c.r[5].w[0]))) + 2));
    return c.r[31].w[0] | kReturn;
}

// ---------------------------------------------------------------- the orders

namespace {
std::uint64_t g_said = 0;  // when the last order was given
constexpr const char *kOrders[] = {"Follow", "March", "Hold"};
}  // namespace

// 0x15EDE0, every picture of a battle. SELECT, which does nothing in Empires, goes through the three orders, as in Xtreme Legends: the game makes the same word of the buttons here (bit 0x200)
std::uint32_t every_picture(Cpu &c) {
    if (ld32(kMode) != kCampaign || ld32(kPlans) != kMyPlans) return 0;
    if (!inside::many() && ld8(row_at(0, kFirst)) != kNotThere) {  // a state was loaded
        const Choice was = note_read();
        if (noted(was)) known(was), std::fprintf(stderr, "[force] %llu: the squads of a saved state are known again: %u\n", static_cast<unsigned long long>(frame_count()), static_cast<unsigned>(inside::many()));
    }
    if (!inside::many()) return 0;
    const std::uint32_t he = ld8(ld32(here().players) + 9);
    if (!(ld32(kFlags) & 0xE00) && he < people() && ld32(character(he) + 0x220) & 0x200) {
        st8(kOrder, static_cast<std::uint8_t>((ld8(kOrder) + 1) % 3));
        g_said = frame_count();
        Guest g(c);
        g.arg(0, 0), g.call(0x195850);
    }
    // DW4_CHIEF=<picture>, for tests, as in dw4ce_loot.cpp: then the enemy's ruler falls, and the battle is won
    if (static const char *chief = std::getenv("DW4_CHIEF"); chief && frame_count() >= std::strtoull(chief, nullptr, 10)) {
        chief = nullptr;
        Guest g(c);
        g.arg(0, here().squads + 255 * kSquadSize), g.call(0x161B40), g.arg(0, 2), g.call(0x145F70);
        std::fprintf(stderr, "[force] the enemy's ruler falls\n");
    }
    // DW4_FORCE_HERE=<picture>, for tests: from then on every squad whose people are not on the field is put to the player's place, once
    if (static const std::uint64_t from = std::getenv("DW4_FORCE_HERE") ? std::strtoull(std::getenv("DW4_FORCE_HERE"), nullptr, 10) : ~0ull; frame_count() >= from)
        for (static std::uint32_t put = 0; const std::uint32_t k : {0u, 1u, 2u, 3u, 4u, 5u})
            if (const std::uint32_t s = here().squads + (kFirst + k) * kSquadSize; !(put >> k & 1) && ld8(s + 0x50) && !(ld32(s + 0x5C) & 1)) {
                Guest g(c);
                put |= 1u << k;
                g.w.f[12] = ld32(character(he)), g.w.f[13] = ld32(character(he) + 8), g.arg(0, s), g.call(0x158AD0);
                std::fprintf(stderr, "[force] %llu: squad %u is put beside the player\n", static_cast<unsigned long long>(frame_count()), kFirst + k);
            }
    return ld32(0x3C8250) ? 0 : orders(c);  // the squads have their turn once in eight pictures
}

// ---------------------------------------------------------------- strength and levels (dw4ce_gear.cpp)

std::uint32_t created(Cpu &c) { return gear::created(c); }                                                                       // 0x1C491C: the character s3 has been made
std::uint32_t struck(Cpu &c) { return gear::met(c.r[20].w[0], c.r[19].w[0], ld32(c.r[29].w[0] + 0x100) != 0), 0; }               // 0x1B9CD0: s4 has hit s3, sp + 0x100: he fell by it
std::uint32_t far_blow(Cpu &c) { return gear::far_met(c, c.r[17].w[0], c.r[16].w[0]), 0; }                                      // 0x15F9B8: out of sight the squad s1 hurts s0 by v0
std::uint32_t far_beaten(Cpu &c) { return gear::far_fell(c.r[17].w[0], c.r[2].w[0]), 0; }                                       // 0x15F9DC: so many of the other squad fell by that
std::uint32_t far_leader(Cpu &c) { return gear::far_fell(c.r[17].w[0], 1), 0; }                                                 // 0x15FB04: and the last of them, who led it
std::uint32_t bar_coloured(Cpu &c) { return inside::green(c.r[5].w[0], ld16(c.r[20].w[0] + 0x398)), 0; }                         // 0x196038: a life bar is ready; the person is the caller's s4

// 0x1456B0: the battle is cleared away
std::uint32_t cleared(Cpu &) {
    if (g_again || running() != Game::Empires) return 0;
    if (on() && ld32(kMode) == kCampaign && ld32(kHowItEnds) & 4) {  // won: who fought in it?
        load();
        std::uint32_t d = 0;
        for (std::uint32_t side = 0; side < 2; ++side)
            for (std::uint32_t i = 0; i < 10; ++i)
                if (const std::uint32_t at = commander_at(side, i); ld16(at + 10) & 1) d |= ld8(at + 1) == 6 ? nanman : ld8(at + 1) == 7 ? turbans : 0u;
        if ((g_won | d) != g_won) g_won |= d, save(), std::fprintf(stderr, "[force] what has been done: %u\n", g_won);
    }
    inside::begin(false), gear::forget(), g_waits = g_brief = false;
    return 0;
}

// ---------------------------------------------------------------- behind the briefing

namespace {
bool chosen_anew() {
    if (!on() || ld32(kPlans) != kMyPlans) return false;
    Choice now = choice();
    now.manual = has_manual();
    return std::memcmp(&now, &g_wanted, sizeof now) != 0;
}
}  // namespace

// 0x146844, v0 how the briefing has ended, 0 START. As in Xtreme Legends (force::briefing_over) the battle was set up before it, and the game has begun to load what it needs. If something was
// chosen since then: the loading is stopped (0x130760, 0x130640) and given back (0x12C690), the battle cleared away (0x1456B0), made anew (0x1450C0) and loaded (0x12C610)
std::uint32_t briefing_over(Cpu &c) {
    if (g_again == 0) {
        g_brief = false;
        if (c.r[2].w[0] != 0 || ld32(kGoesOn) || !chosen_anew()) return 0;
        std::fprintf(stderr, "[force] something was chosen in the briefing: the battle is set up again\n");
        for (std::uint32_t i = 0; i < kItemPlaces; ++i) g_worn[i] = static_cast<std::uint8_t>(ld8(kItems + i));
    }
    const std::uint32_t back = ENTER(0x146844);
    switch (g_again++) {
    case 0: return set(c.r[31], back), ENTER(0x130760);
    case 1: return set(c.r[4], 0), set(c.r[31], back), ENTER(0x130640);
    case 2: return set(c.r[31], back), ENTER(0x12C690);
    case 3: return set(c.r[31], back), ENTER(0x1456B0);
    case 4: return set(c.r[4], kCampaign), set(c.r[31], back), ENTER(0x1450C0);
    case 5:
        for (std::uint32_t i = 0; i < kItemPlaces; ++i) st8(kItems + i, g_worn[i]);
        return set(c.r[31], back), ENTER(0x12C610);
    default: g_again = 0, set(c.r[2], 0); return 0;
    }
}

// 0x1450C0, a battle is about to be set up. Much of it is thrown with dice, whose bases are whose above all, and the map of the briefing shows it: the second time has to throw the same
std::uint32_t set_up(Cpu &) {
    static std::uint32_t seed[2] = {};
    const std::uint32_t at = ld32(0x3740A8) + 0xA8;
    for (std::uint32_t i = 0; i < 2; ++i) g_again ? st32(at + i * 4, seed[i]) : void(seed[i] = ld32(at + i * 4));
    return 0;
}

// ---------------------------------------------------------------- the page

namespace {
constexpr std::uint32_t kPressed = 0x3C86E0, kRepeated = 0x3C86E4, kOver = 0x6116C0, kCount = 0x6116A0, kIds = 0x6116A4, kEntries = 0x652480, kEntry = 0xAD0, kPlaySound = 0x195850, kSetHint = 0x1AE710, kHints = 0x37AE30;
constexpr std::uint32_t kOurId = 12, kOurPlace = 3;  // the fourth entry of the briefing, behind UNIT INFO
constexpr int kZ = 0xFFC0, kLineHigh = 22, kRowsHere = 11;
constexpr std::uint32_t kPlain = 0x808080, kBright = 0xE0E0E0, kGold = 0x40A0C0, kGrey = 0x484848;

struct Page {
    bool open = false, picking = false;
    int row = 0, column = 0, pick = 0, top = 0;
    Choice c{};
} g_page;

void sound(const Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(kPlaySound);
}
// The line of the buttons: the game takes the text from a table, by its number. Ours has a place of its own, so the number is how far that is from the table
void hint(const Cpu &c, const std::string &s) {
    for (std::uint32_t i = 0; i <= s.size(); ++i) st8(kText + i, i < s.size() ? static_cast<std::uint8_t>(s[i]) : 0);
    st32(kLine, kText);
    Guest g(c);
    g.arg(0, (kLine - kHints) / 4), g.arg(1, 0xFFFE), g.arg(2, 1), g.call(kSetHint);
}
void hint(const Cpu &c) { hint(c, g_page.picking ? "\x1bMGSelect  \x1bMAEnter  \x1bMBBack" : "\x1bMESelect  \x1bMAChange  \x1bMCColor  \x1bMBBack"); }

std::string record_name(std::uint32_t record) {
    std::string s;
    for (std::uint32_t at = ld32(here().names + ld16(ld32(kRecords) + record * kRecordSize) * 4); at && s.size() < 30 && ld8(at); ++at) s += static_cast<char>(ld8(at));
    return s;
}
std::string leader_name(int leader) { return swguards::samurai(leader) ? swguards::kLeaders[leader - swguards::kFirstLeader].name : !leader ? "None" : leader <= kUnnamed ? kLeaders[leader - 1].name : record_name(static_cast<std::uint32_t>(leader - kFamous)); }
std::string with_dot(int n) { return n < 1000 ? std::to_string(n) : std::to_string(n / 1000) + "," + std::to_string(1000 + n % 1000).substr(1); }
int width_of(const std::string &s) {
    int w = 0;
    for (const char ch : s) w += draw::advance(ch);
    return w;
}
int spent(bool with_this_row) {
    int sum = 0;
    for (int i = 0; i < static_cast<int>(kMost); ++i)
        if (with_this_row || i != g_page.row) sum += cost_of(g_page.c.slot[static_cast<std::size_t>(i)].leader);
    return sum;
}
Slot &slot_here() { return g_page.c.slot[static_cast<std::size_t>(g_page.row)]; }

struct Option {
    int value;
    bool allowed;
};
std::vector<Option> options() {
    std::vector<Option> list;
    const int r = rank();
    if (g_page.column == 0) {
        const std::uint32_t what = done();
        for (int i = 0; i < kUnitCount; ++i)
            if (there_is(i)) list.push_back({i, may_have(i, r, what)});
        return list;
    }
    const int left = points_at(r) - spent(false);
    for (int i = 0; i <= kUnnamed; ++i) list.push_back({i, cost_of(i) <= left});
    for (int i = kFamous; i < kFamous + kCharacters; ++i)
        if (may_lead(i)) list.push_back({i, cost_of(i) <= left});
    for (int i = swguards::kFirstLeader; i < swguards::kFirstLeader + swguards::kLeaderCount; ++i)
        if (may_lead(i)) list.push_back({i, cost_of(i) <= left});
    return list;
}
int value_now() { return g_page.column ? slot_here().leader : slot_here().unit; }

std::string about(const Option &o) {
    if (g_page.column == 0) {
        const Unit &u = kUnits[o.value];
        if (!g_page.picking) {
            const gear::Kit k = gear::kit(person(player()), o.value);
            const std::string level = "Level " + std::to_string(k.level());
            return k.level() >= gear::kMostLevel ? level + ", the highest." : level + ". " + std::to_string(gear::kKillsForLevel - static_cast<int>(k.kills) % gear::kKillsForLevel) + " K.O. of theirs\nto the next level.";
        }
        if (!o.allowed) return u.need ? u.how : "From merit " + with_dot(kMerit[u.rank]) + " on.";
        if (u.soldier == 3000 + swguards::giant) return "Giants who fight with bare hands.\nThree, or more with larger squads.";
        if (u.soldier == 3000 + swguards::fire_ninja) return "They throw bombs.";
        return u.kind == 2 || u.kind == 3 ? "They shoot from a distance." : u.kind == 7 ? "A machine that breathes fire.\nTwo or three with larger squads." : "They fight at close quarters.";
    }
    const int all = points_at(rank()), left = all - spent(false), cost = cost_of(o.value);
    if (!o.value) return "One of their own leads them.\nLeader points: " + std::to_string(left) + " of " + std::to_string(all) + " left.";
    return "Costs " + std::to_string(cost) + (cost == 1 ? " leader point.\n" : " leader points.\n") + "You have " + std::to_string(left) + " of " + std::to_string(all) + (o.allowed ? " for it." : " left.");
}

void keep() { g_all[person(player())] = g_page.c, save(); }
void take(int value) {
    Slot &s = slot_here();
    if (g_page.column == 0) s.unit = static_cast<std::uint8_t>(value);
    else {
        for (Slot &o : g_page.c.slot)
            if (once_only(value) && o.leader == value) o.leader = 0;  // one character is there once
        s.leader = static_cast<std::uint8_t>(value);
    }
    keep();
}

bool buttons(const Cpu &c) {  // false: he goes back
    Page &p = g_page;
    const std::uint32_t pressed = ld32(kPressed) & 0xFFFF, repeated = ld32(kRepeated) & 0xFFFF;
    const auto at_choice = [&] {
        const auto list = options();
        p.pick = p.top = 0;
        for (std::size_t i = 0; i < list.size(); ++i)
            if (list[i].value == value_now()) p.pick = static_cast<int>(i);
    };
    if (p.picking) {
        const auto list = options();
        const int n = static_cast<int>(list.size());
        if (pressed & 0x1000) p.picking = false, sound(c, 4), hint(c), at_choice();
        else if (repeated & 0x50) p.pick = (p.pick + (repeated & 0x40 ? 1 : n - 1)) % n, sound(c, 0);
        else if (repeated & 0xA0 && n > kRowsHere) p.pick = std::clamp(p.pick + (repeated & 0x20 ? kRowsHere : -kRowsHere), 0, n - 1), sound(c, 0);
        else if (pressed & 0x4000) {
            if (const Option &o = list[static_cast<std::size_t>(p.pick)]; !o.allowed) sound(c, 7);
            else take(o.value), p.picking = false, sound(c, 3), hint(c), at_choice();
        }
    } else {
        const int room = slots(rank());
        if (pressed & 0x1000) return sound(c, 4), false;
        if (repeated & 0x50) p.row = (p.row + (repeated & 0x40 ? 1 : room - 1)) % room, sound(c, 0);
        else if (repeated & 0xA0) p.column ^= 1, sound(c, 0);
        else if (pressed & 0x4000) p.picking = true, sound(c, 3), hint(c);
        else if (pressed & 0x2000) p.c.dye = static_cast<std::uint8_t>((p.c.dye + 1) % std::size(kDyes)), keep(), sound(c, 0);
        at_choice();
    }
    p.top = std::clamp(p.top, std::max(0, p.pick - kRowsHere + 1), p.pick);
    return true;
}

// The dark window of the game, nine pieces, and the plate that lights up where the cursor is: both by the routines its menus use
void window(const Cpu &c, std::uint32_t at, int x, int y, int w, int h) {
    Guest g(c);
    g.arg(0, at), g.arg(1, 9 * 13), g.arg(2, 1), g.call(0x132FD0);
    g.arg(0, at + 16), g.call(0x14FD60);
    const int args[] = {static_cast<int>(at + 16), x, y, kZ, w, h, 0x20, 0x20};
    for (int i = 0; i < 8; ++i) g.arg(i, static_cast<std::uint32_t>(args[i]));
    g.call(0x14FF10);
    pieces::put(c, at, 1 + 9 * 13);
}
void plate(const Cpu &c, std::uint32_t at, int x, int y, int w, int h, std::uint32_t light) {
    Guest g(c);
    g.arg(0, at), g.arg(1, 0x51), g.arg(2, 1), g.call(0x132FD0);
    g.arg(0, at + 16), g.call(0x150AE0);
    const int args[] = {static_cast<int>(at + 16), x, y, kZ, w, h, static_cast<int>(light), 0};
    for (int i = 0; i < 8; ++i) g.arg(i, static_cast<std::uint32_t>(args[i]));
    g.call(0x150BB0);
    pieces::put(c, at, 0x52);
}

// The words of the briefing are ready pictures on one sheet, and the game draws an entry or a title by its number: that many times 28 or 36 lines down. Ours are made of the same letters when the
// game is set up (menu_emp.bin, mods/build_menu_emp.py) and go to places of that sheet where nothing is. From there the game draws them itself, as its own: they grow, fade and light up with them.
constexpr std::uint32_t kSheet = 0x3BC0, kTitle = 0x22B550, kTitleNow = 0x65EDD8, kOurTitle = 7, kMenuFile = 0x45344544, kMenuVersion = 30;  // the game has titles 0 to 5, 6 is none
struct Spot {
    std::uint32_t x, y, w, h;
};
constexpr Spot kEntrySpot{152, 252, 104, 28}, kTitleSpot{104, 216, 152, 36};
std::uint64_t g_closed = 0;  // when our page was left: its title is still fading then

void title(const Cpu &c, std::uint32_t what, std::uint32_t which) {  // what: 0 it comes, 2 it goes
    Guest g(c);
    g.arg(0, what), g.arg(1, which), g.call(kTitle);
}

// Both pictures as one packet for the card; empty when the file is not there. which: 0 the words of the bodyguards, 1 COMMAND
const std::vector<std::uint8_t> &words(int which) {
    static std::vector<std::uint8_t> packets[2];
    static bool asked[2] = {};
    std::vector<std::uint8_t> &packet = packets[which];
    if (std::exchange(asked[which], true)) return packet;
    const int first = 4 + 2 * which;
    std::vector<std::uint8_t> file(0x20000);
    std::FILE *f = os::open(g_options.game_dir + "/menu_emp.bin", "rb");
    file.resize(f ? std::fread(file.data(), 1, file.size(), f) : 0);
    if (f) std::fclose(f);
    std::uint32_t head[18] = {};
    if (file.size() >= sizeof head) std::memcpy(head, file.data(), sizeof head);
    const auto fits = [&](int part, const Spot &s) { return head[3 + 2 * part] == s.w * s.h / 2 && head[2 + 2 * part] + std::size_t{head[3 + 2 * part]} <= file.size(); };
    if (head[0] != kMenuFile || head[1] != kMenuVersion || !fits(first, kEntrySpot) || !fits(first + 1, kTitleSpot)) {
        std::fprintf(stderr, "[force] no menu_emp.bin of version %u: BODYGUARDS and COMMAND have no words\n", kMenuVersion);
        return packet;
    }
    const auto add = [&](std::uint64_t low, std::uint64_t high) {
        const std::uint64_t q[2] = {low, high};
        packet.insert(packet.end(), reinterpret_cast<const std::uint8_t *>(q), reinterpret_cast<const std::uint8_t *>(q) + 16);
    };
    constexpr std::uint64_t kLast = 1ull << 15, kRegisters = 1ull << 60, kImage = 2ull << 58;
    const auto picture = [&](int part, const Spot &s) {
        add(4 | kRegisters, 0xE);
        add(std::uint64_t{kSheet} << 32 | 4ull << 48 | 0x14ull << 56, 0x50);  // four bits each, 256 wide
        add(std::uint64_t{s.x} << 32 | std::uint64_t{s.y} << 48, 0x51), add(s.w | std::uint64_t{s.h} << 32, 0x52), add(0, 0x53);
        add(s.w * s.h / 32 | kImage, 0);
        packet.insert(packet.end(), file.begin() + head[2 + 2 * part], file.begin() + head[2 + 2 * part] + s.w * s.h / 2);
    };
    picture(first, kEntrySpot), picture(first + 1, kTitleSpot);
    add(1 | kLast | kRegisters, 0xE), add(0, 0x3F);  // what was read of the old ones is forgotten
    return packet;
}

void page_drawn(const Cpu &c, std::uint32_t mine) {
    using namespace draw;
    const Page &p = g_page;
    constexpr int kX = 24, kY = 76, kWide = 352, kRight = 392, kRightWide = 228, kHigh = 27, kTall = 6 * 30;
    constexpr int kTroops = kX + 38, kLeader = kX + 182, kLast = kX + kWide - 26, kFoot = kY + kTall + 14, kNames = kRight + 16, kEnd = kRight + kRightWide - 12;
    const int r = rank(), room = slots(r);
    const auto list = options();
    const int rows = std::min<int>(kRowsHere, static_cast<int>(list.size()) - p.top);
    window(c, mine, kX, kY, kWide, kTall + 40);
    window(c, mine + 0x800, kX, kY + kTall + 48, kWide, 62);
    window(c, mine + 0x1000, kRight, kY, kRightWide, kRowsHere * kLineHigh + 40);
    plate(c, mine + 0x1800, p.column ? kLeader - 8 : kTroops - 8, kY + 31 + p.row * kHigh, p.column ? 158 : 142, 24, p.picking ? 0x30 : 0x80);
    if (p.picking) plate(c, mine + 0x1E00, kRight + 8, kY + 29 + (p.pick - p.top) * kLineHigh, kRightWide - 16, kLineHigh, 0x80);
    Packet t(mine + 0x3000);
    const auto at_end = [&](const std::string &s, int x, int y, std::uint32_t colour) { text(t, s, x - width_of(s), y, 300, 0x80, kZ, colour); };
    text(t, "Troops", kTroops, kY + 8, 140, 0x80, kZ, kGold), text(t, "Leader", kLeader, kY + 8, 100, 0x80, kZ, kGold);
    line(t, std::string("Color: ") + kDyes[p.c.dye % std::size(kDyes)], kX + 14, kFoot, 150, 0x80, kZ, kGold);
    at_end("Points " + std::to_string(spent(true)) + " / " + std::to_string(points_at(r)), kLast, kFoot, kPlain);
    for (int i = 0; i < static_cast<int>(kMost); ++i) {
        const int y = kY + 34 + i * kHigh;
        text(t, std::to_string(i + 1), kX + 14, y, 20, 0x80, kZ, i < room ? kGold : kGrey);
        if (i >= room) {
            text(t, "From merit " + with_dot(kMerit[kSlotRank[i]]) + " on", kTroops, y, 270, 0x80, kZ, kGrey);
            continue;
        }
        const Slot &s = p.c.slot[static_cast<std::size_t>(i)];
        const bool here_now = i == p.row && !p.picking;
        line(t, kUnits[s.unit].name, kTroops, y, kLeader - kTroops - 12, 0x80, kZ, here_now && !p.column ? kBright : kPlain);
        line(t, leader_name(s.leader), kLeader, y, kLast - kLeader, 0x80, kZ, here_now && p.column ? kBright : s.leader ? kPlain : kGrey);
    }
    text(t, p.column ? "Leader" : "Troops", kRight + 16, kY + 8, 130, 0x80, kZ, kGold);
    at_end(std::to_string(p.pick + 1) + " / " + std::to_string(list.size()), kEnd, kY + 8, kGrey);
    for (int i = 0; i < rows; ++i) {
        const Option &o = list[static_cast<std::size_t>(p.top + i)];
        const int y = kY + 32 + i * kLineHigh;
        const std::uint32_t colour = !o.allowed ? kGrey : p.picking && p.top + i == p.pick ? kBright : kPlain;
        const std::string much = p.column ? o.value ? std::to_string(cost_of(o.value)) : "" : "Lv" + std::to_string(gear::kit(person(player()), o.value).level());
        line(t, p.column ? leader_name(o.value) : kUnits[o.value].name, kNames, y, kEnd - kNames - (much.empty() ? 0 : width_of(much) + 8), 0x80, kZ, colour);
        if (!much.empty()) at_end(much, kEnd, y, colour);
    }
    text(t, about(list[static_cast<std::size_t>(p.pick)]), kX + 16, kY + kTall + 57, kWide - 30, 0x80, kZ, kPlain);
    if (t.at > mine + kPageRoom) std::fprintf(stderr, "[force] no room for the page: %u\n", t.at - mine);
    pieces::put(c, t.start, t.close());
}
}  // namespace

// 0x218EBC: the briefing (or the pause) has its list of entries. START stays the last one
std::uint64_t g_shown = 0;  // when a picture of the menu before a battle was made last
std::uint32_t briefing_made(Cpu &) {
    g_page = {}, g_shown = frame_count();
    if (!on() || ld32(kMode) != kCampaign || ld32(kFlags) & kDemo || ld32(kCount) != 4 || ld32(kIds) != 0 || ld32(kIds + 12) != 3) return 0;
    st32(kIds + kOurPlace * 4, kOurId), st32(kIds + (kOurPlace + 1) * 4, 3), st32(kCount, 5), g_brief = true;
    return 0;
}

// 0x21AA40, every picture: what was chosen in this menu (a0: 0 the briefing, 1 the pause)
std::uint32_t asked(Cpu &c) {
    if (c.r[4].w[0] == 0 && ld32(kIds + kOurPlace * 4) == kOurId)
        g_brief = true;
    return pause::asked_empires(c);
}

// 0x2194B4, s0 what was chosen: its page. Ours goes round here, a picture each time (0x2190E0)
std::uint32_t page(Cpu &c) {
    if (c.r[16].w[0] != kOurId) return pause::page_empires(c);
    Page &p = g_page;
    if (!p.open) {
        p = {}, p.open = true, p.c = choice();
        bars::look(), hint(c);  // (is the place as empty as we think? said once)
        title(c, 0, kOurTitle);
    } else if (ld32(kOver) || !buttons(c)) {
        p.open = false, title(c, 2, 0);
        return 0;
    }
    set(c.r[31], ENTER(0x2194B4));
    return ENTER(0x2190E0);
}

// 0x22B3EC: the title of a page is made ready. v0 how far down the sheet it lies, t2 how far to the right, t0 and the first word on the stack how wide it is
std::uint32_t title_drawn(Cpu &c) {
    if (ld32(kTitleNow) == kOurTitle) set(c.r[2], kTitleSpot.y), set(c.r[10], kTitleSpot.x), set(c.r[8], kTitleSpot.w), st64(c.r[29].w[0], kTitleSpot.w);
    return 0;
}

// Between two pictures: as long as our entry or its page is to be seen the words are sent, whatever else has been on the sheet meanwhile, and the entry is told where its own is
void words_every_frame() {
    if (running() != Game::Empires || !on() || ld32(kCount) != 5 || ld32(kIds + kOurPlace * 4) != kOurId) return;
    if (frame_count() - g_shown > 8) return;  // who leaves with Select and Start leaves the entries behind in the memory, and other menus have pictures of theirs on that sheet (1.30.4 sent on)
    const std::uint32_t entry = kEntries + kOurPlace * kEntry;
    if (g_page.open) g_closed = frame_count();
    if (ld32(entry + 0xAC0) == 6 && frame_count() - g_closed > 40) return;
    words_sent(0), words_entry(entry);
}
void words_sent(int which) {
    if (const auto &packet = words(which); !packet.empty()) gif::transfer(3, packet.data(), static_cast<std::uint32_t>(packet.size() / 16));
}
void words_entry(std::uint32_t entry) {
    const auto corner = [](std::uint32_t x, std::uint32_t y) { return std::uint64_t{x * 16 + 8} | std::uint64_t{y * 16 + 8} << 16; };
    constexpr Spot s = kEntrySpot;
    st64(entry + 0xA90, 0xAull | std::uint64_t{s.x} << 4 | std::uint64_t{s.x + s.w - 1} << 14 | std::uint64_t{s.y} << 24 | std::uint64_t{s.y + s.h - 1} << 34);
    st64(entry + 0xAA0, corner(s.x, s.y)), st64(entry + 0xAB0, corner(s.x + s.w, s.y + s.h));
}

// 0x1ABAB0: the last that is drawn, in the menus and in the battle
std::uint32_t drawn(Cpu &c) {
    if (c.r[31].w[0] >= 0x2190E0 && c.r[31].w[0] < 0x21AA40) g_shown = frame_count();
    pause::drawn_empires(c);
    const std::uint32_t mine = kPackets + (ld32(draw::kBuffer) & 1) * kPacketRoom;
    if (g_page.open) return bars::look(), page_drawn(c, kPagePackets + (ld32(draw::kBuffer) & 1) * kPageRoom), 0;
    if (!on() && !inside::many()) return 0;
    // which order was given, for two seconds and a half, over the player's own life bar
    if (const std::uint64_t ago = frame_count() - g_said; g_said && inside::many() && ago < 150 && !(ld32(kFlags) & 0xE08)) {
        draw::Packet t(mine);
        const std::string said = std::string("Bodyguards: ") + kOrders[ld8(kOrder) % 3];
        const std::uint32_t alpha = ago < 110 ? 0x80 : static_cast<std::uint32_t>(150 - ago) * 3;
        draw::text(t, said, 42, 352, 300, alpha, 0xFFFE, 0), draw::text(t, said, 40, 350, 300, alpha, 0xFFFE, 0xD0D0D0);  // over its shadow
        pieces::put(c, t.start, t.close());
    }
    return 0;
}

void forget() { g_page = {}, g_brief = false, g_again = 0, g_waits = false, g_said = 0; }

}  // namespace empires
}  // namespace dw4ce::force

namespace dw4ce::empires {
const std::uint32_t kBoltOver = ENTER(0x1E1C68);  // behind an arrow or a bolt that has been drawn (swguards::bolt_drawn)
}
