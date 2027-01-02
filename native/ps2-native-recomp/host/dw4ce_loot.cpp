// WEAPON LOOT and RARE WEAPON LOOT (SETTINGS, Xtreme Legends only): weapons are found instead of raised by experience.
//
// A weapon of ours is a kind (whose it is in the original, 0 to 43), a level (0 to 10, the game shows one more), some power on top and up to four bonuses out of
// the thirteen the game's own best weapons have (kinds 0 to 12, levels 0 to 19). All that somebody finds goes into one inventory for everybody, kept in a file
// beside the memory card, and anybody can be given any of them: the moves go with the weapon. Besides these everybody has the plain weapon he began with.
//
// Officers of the enemy leave them behind in the game's own boxes, one thing each (`defeated`). How good they are goes by the number the game takes for its items as well: the difficulty of
// the map and that of the setting together, 0 to 7 (0x149490). The 10th and 11th weapons (our levels 9 and 10) are only among them with RARE WEAPON LOOT; the
// original's conditions for them are off then. Without it they stand as they are, for whoever carries the weapon they ask for, and the reward comes here.
//
// WEAPON INFO of the briefing is the inventory. It is drawn with what the game draws its own pages with: the panel of a weapon is the game's.
//
// The 19 of Samurai Warriors (dw4ce_dw5.cpp) have kinds of their own, 56 to 74: those are found, carried by anybody and combined like the others, and each of the 19 can carry anybody's. Without their
// disc these weapons are kept in the file and not shown. Their 10th and 11th are won as those of the created officers are (`reward_asked`), with WEAPON LOOT or without it.
//
// The modes with weapons of their own (challenges, versus, Xtreme Mode) are left alone, and so is all that experience has given: it is back with the setting off.
#include "dw4ce_loot.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_gear.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"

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
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce::loot {

using namespace ps2;

namespace {

#define ENTER(address) address##u
#define ENTER_RES(address) address##u  // in the overlay of the results
constexpr std::uint32_t kReturn = 1u;

constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerRecord = 0x196, kPlayerCopy = 0x198, kPlayerNumber = 0x19A, kPlayerKind = 0x1A3;
constexpr std::uint32_t kRecords = 0x362678, kRecordCount = 0x36267C, kRecordSize = 24, kMoves = 6, kWeapon = 0x15;
constexpr std::uint32_t kGained = 0x463FA8, kOfficersGained = 0x7E00100, kGainedSize = 24, kGainedKind = 5;
constexpr std::uint32_t kTable = 0x362AB8, kRow = 16, kLevels = 11, kPower = 4, kBonuses = 8, kNoWeapon = 0x31;
constexpr std::uint32_t kMode = 0x46ECFA, kThere = 0x3626CC;                       // which mode is played; a bit for each player
constexpr std::uint32_t kBoxes = 0x5253E0, kBoxSize = 0x3D0, kBoxCount = 40;
constexpr std::uint32_t kFirstType = 0xC0, kTypes = 64, kItemTypes = 0x17;         // what our boxes are: the place of the weapon in g_lying
constexpr std::uint32_t kSamuraiKinds = dw5::kFirstKind, kFirstMade = 42, kMadeKinds = 5;  // the kinds the 19 have; those of the created officers
constexpr std::uint32_t kKinds = 44, kBonusKinds = kNoBonus, kMostWeapons = 900;

// our own memory, in the last megabyte (kinds::kPlace has its beginning)
constexpr std::uint32_t kOurs = own::kLoot.at, kText = kOurs, kPackets = kOurs + 0x10000, kPacketRoom = 0x10000;
static_assert(kPackets + 2 * kPacketRoom <= own::kLoot.end);

// ---------------------------------------------------------------- the inventory
std::vector<Weapon> g_all, g_asleep;  // the second: weapons of the 19 of Samurai Warriors who are not there now (no disc, or switched off)
std::map<std::uint32_t, std::uint32_t> g_given;  // who has which: the number of the weapon by who he is
std::uint32_t g_next = 1;
std::string g_file;   // what it was read from
struct Middle {  // of the battle that was saved in the middle
    Weapon weapon[2];
    std::uint32_t stage = 0xFFFFFFFF, stage_number = 0;
} g_middle;
Weapon g_battle[2];   // what the players have in the battle that runs
struct Found {  // in this battle, as the page behind it shows it
    std::string name, level;
    int worth = 0;
    bool rare = false;
    std::vector<std::uint8_t> bars;  // the bonuses of a weapon
    Lines lines;
    int items = 0;                   // a squad: how many it can carry, and how many it has beaten
    std::uint32_t kills = 0;
};
std::vector<Found> g_found;
std::uint32_t g_stage = 0xFFFFFFFF, g_stage_number = 0;

std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".weapons"; }

struct Header {
    char mark[4] = {'D', 'W', '4', 'W'};
    std::uint32_t version = 1, weapons = 0, given = 0, next = 1;
    Weapon battle[2];
    std::uint32_t stage = 0xFFFFFFFF, stage_number = 0;  // STAGE DIFFICULTY: the battle, and its number
    Middle middle;
};

bool one_of_19(std::uint32_t kind) { return kind - kSamuraiKinds < dw5::kOfSw1; }
bool known(std::uint32_t kind) { return kind < kKinds || dw5::samurai_kind(kind); }  // a character of this game's, or of one of the 19 who are there
std::vector<std::uint8_t> samurai_kinds() {
    std::vector<std::uint8_t> all;
    for (std::uint32_t k = kSamuraiKinds; k < kSamuraiKinds + dw5::kOfSw1; ++k)
        if (dw5::samurai_kind(k)) all.push_back(static_cast<std::uint8_t>(k));
    return all;
}
// Those of the 19 who are not there go to sleep, and wake when they are back
void sort_out() {
    static std::uint32_t was = 0xFFFFFFFF;
    std::uint32_t now = 0;
    for (const std::uint8_t k : samurai_kinds()) now |= 1u << (k - kSamuraiKinds);
    if (std::exchange(was, now) == now && g_asleep.empty()) return;
    std::vector<Weapon> both;
    both.swap(g_asleep), both.insert(both.end(), g_all.begin(), g_all.end()), g_all.clear();
    std::stable_sort(both.begin(), both.end(), [](const Weapon &a, const Weapon &b) { return a.id < b.id; });
    for (const Weapon &w : both) (known(w.kind) ? g_all : g_asleep).push_back(w);
}

// The packages 6 to 9 of 1.22, never public, drew from all forty: what does not belong on a weapon goes, the others move up
void clean(Weapon &w) {
    int n = 0;
    for (const Bonus &b : std::array<Bonus, 4>{w.bonus[0], w.bonus[1], w.bonus[2], w.bonus[3]})
        if (b.kind < kBonusKinds) w.bonus[n++] = b;
    while (n < 4) w.bonus[n++] = Bonus{};
}

void load() {
    if (g_file == path() && !g_file.empty()) return sort_out();
    g_file = path(), g_all.clear(), g_asleep.clear(), g_given.clear(), g_next = 1;
    std::FILE *f = g_file.empty() ? nullptr : (files::settle(), os::open(g_file, "rb"));
    if (!f) return;
    Header h;
    if (std::fread(&h, sizeof h, 1, f) == 1 && !std::memcmp(h.mark, "DW4W", 4) && h.version == 1 && h.weapons <= 100000 && h.given <= 100000) {
        for (std::uint32_t i = 0; i < h.weapons; ++i) {
            Weapon w;
            if (std::fread(&w, sizeof w, 1, f) != 1) break;
            if ((w.kind < kKinds || one_of_19(w.kind)) && w.level < kLevels) clean(w), (known(w.kind) ? g_all : g_asleep).push_back(w);
        }
        for (std::uint32_t i = 0; i < h.given; ++i) {
            std::uint32_t pair[2];
            if (std::fread(pair, sizeof pair, 1, f) != 1) break;
            g_given[pair[0]] = pair[1];
        }
        g_next = h.next;
        g_battle[0] = h.battle[0], g_battle[1] = h.battle[1], clean(g_battle[0]), clean(g_battle[1]), g_stage = h.stage, g_stage_number = h.stage_number, g_middle = h.middle;
    }
    std::fclose(f);
    std::fprintf(stderr, "[loot] %u weapons, %u people have one of them\n", static_cast<unsigned>(g_all.size()), static_cast<unsigned>(g_given.size()));
    if (!g_asleep.empty()) std::fprintf(stderr, "[loot] and %u of Samurai Warriors, which is not there\n", static_cast<unsigned>(g_asleep.size()));
}

void save() {
    if (path().empty()) return;
    Header h;
    std::vector<Weapon> all = g_all;
    all.insert(all.end(), g_asleep.begin(), g_asleep.end());
    h.weapons = static_cast<std::uint32_t>(all.size()), h.given = static_cast<std::uint32_t>(g_given.size()), h.next = g_next;
    h.battle[0] = g_battle[0], h.battle[1] = g_battle[1], h.stage = g_stage, h.stage_number = g_stage_number, h.middle = g_middle;
    std::vector<std::uint8_t> file(sizeof h + all.size() * sizeof(Weapon) + g_given.size() * 8);
    std::memcpy(file.data(), &h, sizeof h);
    if (!all.empty()) std::memcpy(file.data() + sizeof h, all.data(), all.size() * sizeof(Weapon));
    std::size_t at = sizeof h + all.size() * sizeof(Weapon);
    for (const auto &[who, what] : g_given) {
        const std::uint32_t pair[2] = {who, what};
        std::memcpy(file.data() + at, pair, sizeof pair), at += sizeof pair;
    }
    files::keep(path(), std::move(file));
}

const Weapon *find(std::uint32_t id) {
    if (id)
        for (const Weapon &w : g_all)
            if (w.id == id) return &w;
    return nullptr;
}

// ---------------------------------------------------------------- who is who
std::uint32_t player_at(std::uint32_t player) { return kPlayers + player * kPlayerSize; }
std::uint32_t player_number(std::uint32_t player) { return ld8(player_at(player) + kPlayerNumber); }
bool there(std::uint32_t player) { return ld32(kThere) >> player & 1; }
constexpr std::uint32_t kGuest = 0x30000;  // the characters of other games (dw4ce_dw5.cpp)
bool of_19(std::uint32_t who) { return who >= kGuest && dw5::samurai(who - kGuest); }
bool guest(std::uint32_t player) {  // those of Dynasty Warriors 5 keep their own weapons, which grow with experience, and leave what is found to the others
    const std::uint32_t who = person(player_number(player));
    return who >= kGuest && !of_19(who);
}

}  // namespace

// A number of the game's (0 to 45, 47 and 48 for one of the officers, or one of the select screen's), for the file: who it is
std::uint32_t person(std::uint32_t number) {
    if (number < 42) return number + 1;
    if (number < 46) return 0x10000 + edited::file_at(number - 42);
    if (number == 47 || number == 48 || number >= officers::kEach) {
        const std::uint32_t record = number >= officers::kEach ? number - officers::kEach : officers::chosen_by(number - 47);
        if (dw5::is(record)) return kGuest + record;
        if (record < ld32(kRecordCount)) return 0x20000 + ld16(ld32(kRecords) + record * kRecordSize);
    }
    return 0;
}

namespace {

// The kind of weapon he has in the original
std::uint32_t own_kind(std::uint32_t number) {
    if (const std::uint32_t kind = edited::weapon_of_19(number)) return kind;
    if (number < 46) return ld8(kGained + number * kGainedSize + kGainedKind);
    const std::uint32_t who = person(number);
    if (of_19(who)) return ld8(ld32(kRecords) + (who - kGuest) * kRecordSize + kWeapon);
    return who >= 0x20000 && who < kGuest ? ld8(kOfficersGained + (who - 0x20000) * kGainedSize + kGainedKind) : kNoWeapon;
}

// What he fights with. False: this is nobody we know, or he has no weapon at all
bool weapon_of(std::uint32_t number, Weapon &out) {
    const std::uint32_t who = person(number), kind = who ? own_kind(number) : kNoWeapon;
    if (!known(kind)) return false;
    out = Weapon{};
    out.kind = static_cast<std::uint8_t>(kind);
    load();
    if (const auto it = g_given.find(who); it != g_given.end())
        if (const Weapon *w = find(it->second)) out = *w;
    static const char *hold = std::getenv("DW4_LOOT_HOLD");  // <kind>:<level>, for tests: every player carries that
    static const Weapon held = [] {
        Weapon w;
        int kind = 0, level = 8;
        if (hold && std::sscanf(hold, "%d:%d", &kind, &level) >= 1) w.id = 0xFFFFFFFF, w.kind = static_cast<std::uint8_t>(kind), w.level = static_cast<std::uint8_t>(level), w.extra = 2, w.bonus[0] = {0, 10}, w.bonus[1] = {3, 15};
        return w;
    }();
    if (hold) out = held;
    return true;
}

bool mode_has_loot() {
    const std::uint32_t mode = ld8(kMode);
    return mode != 6 && mode != 7 && mode != 0x11;
}

// ---------------------------------------------------------------- finding them
std::mt19937 &dice() {
    static std::mt19937 d([] { const char *e = std::getenv("DW4_LOOT_SEED"); return e ? static_cast<unsigned>(std::atoi(e)) : std::random_device{}(); }());
    return d;
}
}  // namespace
double chance() { return std::uniform_real_distribution<double>(0, 1)(dice()); }
int around(double middle, double width, int least, int most) {
    return std::clamp(static_cast<int>(std::lround(std::normal_distribution<double>(middle, width)(dice()))), least, most);
}
int hardness() {
    static const char *fixed = std::getenv("DW4_LOOT_D");  // for tests: as if the battle were this hard
    return fixed ? std::atoi(fixed) : std::clamp<int>(ld8(0x46ECF9) + (ld8(0x46ECFB) & 3), 0, 7);
}
namespace {

void roll_bonuses(Weapon &w, int count, double middle, double width) {
    std::array<int, kBonusKinds> kinds;
    for (int i = 0; i < static_cast<int>(kBonusKinds); ++i) kinds[i] = i;
    std::shuffle(kinds.begin(), kinds.end(), dice());
    for (int i = 0; i < 4; ++i) w.bonus[i] = i < count ? Bonus{static_cast<std::uint8_t>(kinds[i]), static_cast<std::uint8_t>(around(middle, width, 0, 19))} : Bonus{};
}

// A weapon somebody of the enemy leaves behind; the better the harder the battle is, and the higher he stands
Weapon roll(double luck, bool famous) {
    const double hard = hardness() + (famous ? 0.5 : 0) + luck / 50;
    Weapon w;
    // every other one is of the kind the player's officer has, the others are anybody's
    const std::vector<std::uint8_t> theirs = samurai_kinds();  // one as often as another
    const std::uint32_t any = static_cast<std::uint32_t>(dice()() % (kKinds + theirs.size()));
    w.kind = any < kKinds ? static_cast<std::uint8_t>(any) : theirs[any - kKinds];
    if (chance() < 0.5) {
        const std::uint32_t player = there(1) && dice()() & 1 ? 1 : 0, own = own_kind(player_number(player));
        if (known(own)) w.kind = static_cast<std::uint8_t>(own);
    }
    const double rare = settings().rare_loot ? hard * hard * hard / 343 : 0;  // 0 to 1 at the hardest
    const double one = chance();
    if (one < rare * 0.04) w.level = 10;
    else if (one < rare * 0.12) w.level = 9;
    else w.level = static_cast<std::uint8_t>(around(0.4 + hard * 1.05, 1.3, 0, 8));
    int count = 0;
    if (w.level == 10) count = 4;
    else if (w.level == 9) count = chance() < 0.4 ? 4 : 3;
    else
        for (int i = 0; i < 3; ++i) count += chance() < 0.25 + hard * 0.07;
    roll_bonuses(w, count, (w.level >= 9 ? 5 : 1.5) + hard * 1.7, 3);
    w.extra = static_cast<std::uint8_t>(around(hard * 0.35, 1.2, 0, 5));
    return w;
}

struct Lying {  // what is in the boxes on the ground
    enum What { nothing, weapon, arm, item } what = nothing;  // arm, item: for the squads
    Weapon w;
    gear::Item i;
} g_lying[kTypes];
std::uint32_t g_lying_next = 0;

std::string name_of(const Cpu &c, const Weapon &w) {
    Guest g(c);
    g.arg(0, w.kind), g.arg(1, w.level == 10 ? 4 : w.level / 3);
    std::string s;
    for (std::uint32_t at = g.call(0x145CF0); at && s.size() < 40 && ld8(at); ++at) s += static_cast<char>(ld8(at));
    return s;
}
}  // namespace
std::string bonus_name(const Cpu &c, const Bonus &b) {
    Guest g(c);
    g.arg(0, b.kind);
    std::string s;
    for (std::uint32_t at = g.call(0x145D40); at && s.size() < 40 && ld8(at); ++at) s += static_cast<char>(ld8(at));
    return s;
}
void note(const std::string &name, const std::string &level, int worth, bool rare, const Lines &lines) { g_found.push_back({name, level, worth, rare, {}, lines, 0, 0}); }
void note_squad(const std::string &name, int level, bool more, std::uint32_t kills, int items) { g_found.push_back({name, "Lv" + std::to_string(level), 100000, more, {}, {}, items, kills}); }
namespace {
void told(const Cpu &c, const char *what, const Weapon &w) {
    std::string bonuses;
    for (const Bonus &b : w.bonus)
        if (b.kind < kBonusKinds) bonuses += ", " + bonus_name(c, b) + " " + std::to_string(b.level + 1);
    std::fprintf(stderr, "[loot] %s %s Lv%d +%d%s\n", what, name_of(c, w).c_str(), w.level + 1, w.extra, bonuses.c_str());
}

void take(const Cpu &c, Weapon w, const char *how) {
    load();
    w.id = g_next++, w.is_new = 1;
    if (g_all.size() >= kMostWeapons) {  // the weakest of those nobody has makes room
        auto worst = g_all.end();
        for (auto it = g_all.begin(); it != g_all.end(); ++it) {
            if (std::any_of(g_given.begin(), g_given.end(), [&](const auto &p) { return p.second == it->id; })) continue;
            if (worst == g_all.end() || it->worth() < worst->worth()) worst = it;
        }
        if (worst != g_all.end()) g_all.erase(worst);
    }
    g_all.push_back(w);
    const std::uint32_t row = ld32(kTable) + (w.kind * kLevels + w.level) * kRow;
    Lines lines = {{"Power", "+" + std::to_string(ld8(row + kPower) + w.extra)}, {"Attacks", std::to_string(ld8(row + 2))}};
    Found f{name_of(c, w), "Lv" + std::to_string(w.level + 1), w.worth(), w.level >= 9, {}, {}, 0, 0};
    for (const Bonus &b : w.bonus)
        if (b.kind < kBonusKinds) lines.push_back({bonus_name(c, b), "Lv" + std::to_string(b.level + 1)}), f.bars.push_back(b.level);
    f.lines = lines, g_found.push_back(f);
    told(c, how, w);
    save();
}

// ---------------------------------------------------------------- what the game is told
struct Asked { std::uint32_t kind = kNoWeapon, level = 0; } g_asked;  // whose weapon was asked for last: the questions about its level only say the kind
const Weapon *g_shown = nullptr;   // while the game draws the panel of this one, or reckons with it
bool g_shown_as_best = false;      // with the four lines only its 11th weapons have

// While it lives the row of the 11th weapon of a kind says what is to be known of one of ours, and the game thinks it has that before it
struct AsBest {
    std::uint32_t at = 0;
    std::array<std::uint64_t, 2> was{};
    explicit AsBest(const Weapon &w) {
        const std::uint32_t table = ld32(kTable), row = table + (w.kind * kLevels + w.level) * kRow;
        at = table + (w.kind * kLevels + 10) * kRow;
        was = {ld64(at), ld64(at + 8)};
        st8(at + 2, ld8(row + 2)), st8(at + kPower, static_cast<std::uint8_t>(ld8(row + kPower) + w.extra));
        for (std::uint32_t i = 0; i < 4; ++i) st8(at + kBonuses + i * 2, w.bonus[i].kind), st8(at + kBonuses + i * 2 + 1, w.bonus[i].level);
        if (w.level != 10) st8(at + 2, ld8(row + 2));
        g_shown = &w, g_shown_as_best = true;
    }
    ~AsBest() { st64(at, was[0]), st64(at + 8, was[1]), g_shown = nullptr, g_shown_as_best = false; }
    AsBest(const AsBest &) = delete;
};

// Which player this record is
int player_of_record(std::uint32_t record) {
    for (std::uint32_t p = 0; p < 2; ++p)
        if (there(p) && (record == ld16(player_at(p) + kPlayerCopy) || record == ld32(kRecordCount) - 4 + p)) return static_cast<int>(p);
    return -1;
}

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }

}  // namespace

int Weapon::worth() const {
    int sum = level * 20 + extra * 3;
    for (const Bonus &b : bonus)
        if (b.kind < kBonusKinds) sum += 10 + b.level;
    return sum;
}

const std::vector<Weapon> &all() { return load(), g_all; }
std::uint32_t carried_by(std::uint32_t player) {
    load();
    const auto it = g_given.find(person(player_number(player)));
    return it == g_given.end() ? 0 : it->second;
}
std::string weapon_name(const Cpu &c, const Weapon &w) { return name_of(c, w); }
int weapon_power(const Weapon &w) { return static_cast<int>(ld8(ld32(kTable) + (w.kind * kLevels + w.level) * kRow + kPower)) + w.extra; }
void keep_stage(std::uint32_t battle, int number) { load(), g_stage = battle, g_stage_number = static_cast<std::uint32_t>(number), save(); }
bool kept_stage(std::uint32_t &battle, std::uint32_t &number) { return load(), battle = g_stage, number = g_stage_number, g_stage != 0xFFFFFFFF; }

bool on() { return running() == Game::Xl && complete_edition() && settings().loot && mode_has_loot(); }

// 0x1BF610: a blow of a player's at an officer gives his weapon experience: it is counted (0x146820), shown (0x1F2EF0) and heard. There is none
std::uint32_t learns(Cpu &c) {
    if (const std::uint32_t record = ld32(character(c.r[4].w[0]) + 0x19C); !on() || (dw5::is(record) && !dw5::samurai(record))) return 0;
    static bool told = false;
    if (!told) told = true, std::fprintf(stderr, "[loot] no experience for weapons\n");
    return c.r[31].w[0] | kReturn;
}

// 0x13CEC0: which kind of weapon has a0?
std::uint32_t kind_asked(Cpu &c) {
    Weapon w;
    if (!on()) {
        const std::uint32_t kind = edited::weapon_of_19(c.r[4].w[0]);  // a created officer with a weapon of the 19: what the game reads is the plain one he has without them
        return kind ? set(c.r[2], kind), c.r[31].w[0] | kReturn : 0;
    }
    if (!weapon_of(c.r[4].w[0], w)) return 0;
    if (g_shown) w = *g_shown;
    g_asked = {w.kind, w.level};
    set(c.r[2], w.kind);
    return c.r[31].w[0] | kReturn;
}

namespace {
// The level of the kind of weapon a0, -1: not one of a player's
int level_asked(const Cpu &c) {
    const std::uint32_t kind = c.r[4].w[0], back = c.r[31].w[0];
    if (!on() || back >= 0x600000) return -1;                       // the encyclopedia and the others go on by experience
    if (g_shown && kind == g_shown->kind) return g_shown->level;
    if (back >= 0x1772C0 && back < 0x177F00) {                      // may the conditions of a 4th or 5th weapon come true?
        if (settings().rare_loot) return 0;
        int best = 0;
        for (std::uint32_t p = 0; p < 2; ++p)
            if (Weapon w; there(p) && weapon_of(player_number(p), w) && w.kind == kind) best = std::max<int>(best, w.level);
        return best;
    }
    if (g_asked.kind == kind) return static_cast<int>(g_asked.level);
    for (std::uint32_t p = 0; p < 2; ++p)
        if (Weapon w; there(p) && weapon_of(player_number(p), w) && w.kind == kind) return w.level;
    return -1;
}
}  // namespace

// 0x13D5B0: its level, and 0x13D530: which of its five names it has
std::uint32_t level_wanted(Cpu &c) {
    const int level = level_asked(c);
    if (level < 0) return 0;
    set(c.r[2], g_shown && g_shown_as_best ? 10u : static_cast<std::uint32_t>(level));
    return c.r[31].w[0] | kReturn;
}
std::uint32_t name_wanted(Cpu &c) {
    const int level = level_asked(c);
    if (level < 0) return 0;
    set(c.r[2], level == 10 ? 4u : static_cast<std::uint32_t>(level) / 3);
    return c.r[31].w[0] | kReturn;
}

// 0x13DED0, before dw4ce_unique.cpp's: the weapon of a record
void record_asked(std::uint32_t record) {
    if (!on()) return;
    const int p = player_of_record(record);
    if (Weapon w; p >= 0 && weapon_of(player_number(static_cast<std::uint32_t>(p)), w)) g_asked = {w.kind, w.level};
}

// ---------------------------------------------------------------- the battle

namespace {
struct Results {
    bool open = false, done = false;
    int step = 0, row = 0, top = 0;
    std::uint32_t back = 0, player = 0;
} g_results;
}

namespace {
struct Changed { std::uint32_t record = 0xFFFF; std::uint8_t moves = 0, weapon = 0, now = 0; } g_changed[2];
std::vector<Changed> g_lent;  // officers who lead a squad with a weapon out of the inventory
}

int in_battle(std::uint32_t player, std::uint32_t kind) { return on() && player < 2 && g_battle[player].kind == kind ? g_battle[player].level : -1; }
int level_of_own(std::uint32_t number, std::uint32_t kind) {
    Weapon w;
    return !on() ? -1 : weapon_of(number, w) && w.kind == kind ? w.level : 0;
}
int level_shown(std::uint32_t record) {
    if (!on() || !dw5::samurai(record)) return -1;
    load();
    const auto it = g_given.find(kGuest + record);
    const Weapon *w = it == g_given.end() ? nullptr : find(it->second);
    return w && w->kind == ld8(ld32(kRecords) + record * kRecordSize + kWeapon) ? w->level : 0;
}

// 0x177E20 and 0x1772C0: what a stage asks of a player before it gives him the 10th weapon of a kind (a0) or the 11th: that he plays it, has its 9th or 10th, and how hard the battle is; the rest
// stands in the stage's own script. There is nothing for the kinds of the 19, so they share what it has for the five kinds of the created officers (42 to 46): any of them will do
namespace {
std::uint32_t reward_asked(Cpu &c, bool best) {
    const std::uint32_t kind = ld16(c.r[4].w[0]);
    if (kind - kFirstMade >= kMadeKinds || running() != Game::Xl) return 0;
    std::uint32_t who = 0;
    bool any = false;
    Guest g(c);
    for (std::uint32_t p = 0; p < 2; ++p) {
        const std::uint32_t his = ld8(player_at(p) + kPlayerKind);
        if (!there(p) || (his != kind && !dw5::samurai_kind(his))) continue;
        int level = -1;
        Weapon w;
        if (!on()) g.arg(0, his), level = static_cast<int>(g.call(0x13D5B0));
        else if (!settings().rare_loot && weapon_of(player_number(p), w) && w.kind == his) level = w.level;
        any |= his != kind;
        if (level == (best ? 9 : 8)) who |= 1u << p;
    }
    if (!any) return 0;  // nobody of the 19: as the game has it
    if (who && (best ? g.call(0x1494B0) == 0 || (g.call(0x149350) & 0xFF) < 0x2D : g.call(0x1494D0) != 2)) who = 0;
    static std::uint32_t told = 0;
    if (who && std::exchange(told, kind * 2 + best + 1) != kind * 2 + best + 1) std::fprintf(stderr, "[loot] one of the 19 may win the %s weapon here, as a created officer with kind %u\n", best ? "11th" : "10th", kind);
    set(c.r[2], who);
    return c.r[31].w[0] | kReturn;
}
}  // namespace
std::uint32_t tenth_asked(Cpu &c) { return reward_asked(c, false); }
std::uint32_t eleventh_asked(Cpu &c) { return reward_asked(c, true); }

// A battle is about to put together which moves it needs: the players' records say theirs
bool continues(const Cpu &c) { return Guest(c).call(0x14D800) != 0; }
void middle_saved() { g_middle = {{g_battle[0], g_battle[1]}, g_stage, g_stage_number}, save(); }
void battle(const Cpu &c) {
    g_changed[0] = g_changed[1] = {};
    bool armed = false;
    if (!on()) {  // a created officer with a weapon of the 19: his record has a plain one (dw4ce_edited.cpp), and in the copy of it that this battle has his own takes its place
        for (std::uint32_t p = 0; p < 2; ++p)
            if (const std::uint32_t kind = there(p) ? edited::weapon_of_19(player_number(p)) : 0) st8(ld32(kRecords) + ld16(player_at(p) + kPlayerCopy) * kRecordSize + kWeapon, static_cast<std::uint8_t>(kind)), armed = true;
        if (armed) dw5::battle();
        return;
    }
    load();
    if (continues(c)) {  // CONTINUE: each has again what he had then, if it is still there
        g_stage = g_middle.stage, g_stage_number = g_middle.stage_number;
        for (std::uint32_t p = 0; p < 2; ++p) {
            if (!there(p)) continue;
            const std::uint32_t who = person(player_number(p));
            if (!g_middle.weapon[p].id) g_given.erase(who);
            else if (find(g_middle.weapon[p].id)) g_given[who] = g_middle.weapon[p].id;
        }
    }
    for (std::uint32_t p = 0; p < 2; ++p) {
        if (!there(p)) continue;
        Weapon w;
        if (!weapon_of(player_number(p), w)) continue;
        g_battle[p] = w;
        const std::uint32_t record = ld16(player_at(p) + kPlayerCopy), at = ld32(kRecords) + record * kRecordSize, first = ld32(kRecords) + ld16(player_at(p) + kPlayerRecord) * kRecordSize;
        const std::uint32_t moves = ld8(first + kMoves), weapon = ld8(first + kWeapon);
        const std::uint32_t own = edited::weapon_of_19(player_number(p));
        if ((w.id || own) && w.kind != ld8(at + kWeapon)) {
            if (!own || !dw5::samurai_kind(w.kind)) g_changed[p] = {record, static_cast<std::uint8_t>(moves), static_cast<std::uint8_t>(weapon), w.kind};  // (else he keeps it in scenes, as the 19 do)
            armed |= own != 0;
            st8(at + kMoves, w.kind), st8(at + kWeapon, w.kind);
        }
        std::fprintf(stderr, "[loot] %llu: player %u (number %u, record %u of %u) fights with kind %u level %u, his own is %u with the moves %u\n", static_cast<unsigned long long>(frame_count()), p + 1, player_number(p), record, static_cast<unsigned>(ld16(player_at(p) + kPlayerRecord)),
                     w.kind, w.level, weapon, moves);
    }
    if (armed || g_changed[0].record != 0xFFFF || g_changed[1].record != 0xFFFF) dw5::battle();  // whose moves are needed has changed
    g_found.clear(), g_results = {};
    save();
}

// Does a player carry something else than when the battle was set up? The game does that before the briefing
bool chosen_anew() {
    if (!on()) return false;
    for (std::uint32_t p = 0; p < 2; ++p) {
        Weapon w;
        if (!there(p) || !weapon_of(player_number(p), w)) continue;
        w.is_new = g_battle[p].is_new;
        if (std::memcmp(&w, &g_battle[p], sizeof w)) return true;
    }
    return false;
}

void give_back() {
    if (ld32(kRecordCount) > 300)
        for (const Changed &r : g_lent)
            if (const std::uint32_t at = ld32(kRecords) + r.record * kRecordSize; ld8(at + kWeapon) == r.now) st8(at + kMoves, r.moves), st8(at + kWeapon, r.weapon);
    g_lent.clear();
}
void lend(std::uint32_t record, std::uint8_t kind) {
    const std::uint32_t at = ld32(kRecords) + record * kRecordSize;
    if (ld8(at + kWeapon) == kind && ld8(at + kMoves) == kind) return;
    g_lent.push_back({record, static_cast<std::uint8_t>(ld8(at + kMoves)), static_cast<std::uint8_t>(ld8(at + kWeapon)), kind});
    st8(at + kMoves, kind), st8(at + kWeapon, kind);
}
bool changed_record(std::uint32_t record, std::uint8_t &moves, std::uint8_t &weapon, std::uint8_t &now) {
    for (const Changed &r : g_lent)
        if (r.record == record) return moves = r.moves, weapon = r.weapon, now = r.now, true;
    for (const Changed &r : g_changed)
        if (r.record == record && r.record != 0xFFFF) return moves = r.moves, weapon = r.weapon, now = r.now, true;
    return false;
}
bool any_changed() { return !g_lent.empty() || g_changed[0].record != 0xFFFF || g_changed[1].record != 0xFFFF; }

// 0x1C97E0: the bonuses of the 11th weapon for the character a0. A player's: those of his weapon, whichever it is
std::uint32_t bonuses(Cpu &c) {
    if (!on()) return 0;
    const std::uint32_t number = c.r[4].w[0], at = character(number);
    const int p = player_of_record(ld32(at + 0x19C));
    if (p < 0) return 0;
    const Weapon &w = g_battle[p];
    if (w.kind * kLevels + w.level != ld16(at + 0x19A)) return 0;
    st8(at + 0x1E6, static_cast<std::uint8_t>(std::min<std::uint32_t>(ld8(at + 0x1E6) + w.extra, 0xFA)));
    if (static const char *mount = std::getenv("DW4_MOUNT"); mount) {  // for tests: he has this harness, 19 to 23
        Guest g(c);
        g.arg(0, number), g.arg(1, static_cast<std::uint32_t>(std::atoi(mount))), g.arg(2, 0), g.call(0x1B9240);
    }
    for (const Bonus &b : w.bonus) {
        if (b.kind >= kBonusKinds) continue;
        Guest g(c);
        g.arg(0, number), g.arg(1, b.kind), g.arg(2, b.level), g.call(0x1B9240);
    }
    std::fprintf(stderr, "[loot] player %d in battle: weapon %u level %u, attack %u, defence %u, life %u, Musou %u\n", p + 1, w.kind, w.level, ld8(at + 0x1E6), ld8(at + 0x1E7), ld16(at + 0x1DC), ld16(at + 0x1E2));
    return c.r[31].w[0] | kReturn;
}

// 0x1BFAB0: a0 was defeated. An officer of the enemy leaves ONE thing, whatever the battle's own table had for him (the owner's shares, 2026-12-29): in 100 a sword
// 15, a shield 15, a weapon 30 (half of them for the player's character), a weapon for the squads 20, an item for them 20. Without the squads these last forty are item
// boxes of the game. How much a sword or shield gives stays with the battle's table, where it has one of the two for him.
std::uint32_t defeated(Cpu &c) {
    if (!on() || ld32(0x3626F0) & 0x4E00) return 0;
    const std::uint32_t number = c.r[4].w[0], at = character(number), record = ld32(at + 0x19C);
    constexpr std::uint32_t kNamed = 300;  // records from there on are the nameless: captains, sergeants, guards of a gate. They leave what the game says
    const bool famous = record < 42 || record >= ld32(kRecordCount) - 8;
    if (!famous && record >= kNamed) return 0;
    Guest g(c);
    g.arg(0, number);
    if (g.call(0x1C8C30) != 1) return 0;     // not of the enemy
    g.arg(0, number);
    const std::uint32_t member = g.call(0x16C3C0);
    g.arg(0, member);
    if (!g.call(0x16BFA0)) return 0;         // he leads nobody
    g.arg(0, member);
    if (g.call(0x16C300)) return 0;          // (the game asks this too)
    const double luck = std::clamp(static_cast<double>(static_cast<std::int16_t>(ld16(character(ld8(0x55B850)) + 0x20E))) + gear::luck(), 0.0, 50.0);
    static const char *always = std::getenv("DW4_LOOT_ALWAYS"), *fixed = std::getenv("DW4_DROP");  // for tests: always a weapon; DW4_DROP=<0 to 99>: that place in the table
    const double one = always && *always != '0' ? 45 : fixed ? std::atof(fixed) : chance() * 100;
    enum What { attack, defence, weapon, box, arm, item };
    static constexpr const char *kWhat[] = {"a sword", "a shield", "a weapon", "an item box", "a weapon for squads", "an item for squads"};
    const What what = one < 15 ? attack : one < 30 ? defence : one < 60 ? weapon : !gear::on() ? box : one < 80 ? arm : item;
    std::uint32_t type = 0x16;               // an item box, what is in it the game throws when it is taken
    if (what == attack || what == defence) {
        g.arg(0, number), g.arg(1, 0);
        const std::uint32_t his = g.call(0x1B8010), step = his >= 5 && his <= 12 ? (his - 5) % 4 : static_cast<std::uint32_t>(std::min(hardness() / 2, 3));
        type = (what == attack ? 5 : 9) + step;
    } else if (what != box) {
        const std::uint32_t place = g_lying_next++ % kTypes;
        Lying &l = g_lying[place];
        l = {};
        if (what == weapon) l.what = Lying::weapon, l.w = roll(luck, famous);
        else if (what == arm) l.what = Lying::arm, l.w = gear::roll_arm(luck, famous);
        else l.what = Lying::item, l.i = gear::roll_item(c, luck);
        type = kFirstType + place;
    }
    for (std::uint32_t i = 0; i < 16; i += 4) st32(g.scratch + i, ld32(at + i));
    if (std::bit_cast<float>(ld32(at + 0x30)) < std::bit_cast<float>(ld32(g.scratch + 4))) st32(g.scratch + 4, ld32(at + 0x30));
    g.arg(0, type), g.arg(1, g.scratch), g.arg(2, 0xE10), g.arg(3, number);
    const bool lies = g.call(0x1B8110) != 0;
    std::fprintf(stderr, "[loot] %llu: record %u leaves %s%s\n", static_cast<unsigned long long>(frame_count()), record, kWhat[what], lies ? "" : ", but there are too many boxes");
    if (type >= kFirstType && g_lying[type - kFirstType].what == Lying::weapon) told(c, "left behind:", g_lying[type - kFirstType].w);
    for (std::uint32_t i = 0; i < kBoxCount && type >= kFirstType; ++i)
        if (const std::uint32_t at_box = kBoxes + i * kBoxSize; ld32(at_box + 0x3C0) && ld16(at_box + 0x3CC) == type && !ld16(at_box + 0x3C8)) st8(at_box + 0x3CE, g_lying[type - kFirstType].what != Lying::item && g_lying[type - kFirstType].w.level >= 9 ? 1 : 0);
    return c.r[31].w[0] | kReturn;
}

// DW4_FALLS=<picture>:<how often>, for tests: from then on the officers of the enemy who are near "fall" so often, and the player takes what they leave at once
void falls(const Cpu &c) {
    static const char *chief = std::getenv("DW4_CHIEF");  // DW4_CHIEF=<picture>: then the commander of the enemy falls, and the battle is won
    static bool fell = false;
    if (chief && !fell && frame_count() >= std::strtoull(chief, nullptr, 10)) {
        fell = true;
        for (std::uint32_t i = 0; i < kSquadCount; ++i) {
            const std::uint32_t squad = here().squads + i * kSquadSize;
            static const char *row = std::getenv("DW4_CHIEF_ROW");  // DW4_CHIEF_ROW=<n>: not the commander but the n-th squad of the enemy, from 0
            if (row && ld8(squad + 0x4E) == 1 && ld8(squad + 0x50)) {
                static int seen = 0;
                if (seen++ != std::atoi(row)) continue;
            } else if (row || !ld8(squad + 0x50) || ld8(squad + 0x4E) != (std::getenv("DW4_CHIEF_OURS") ? 0 : 1) || ld8(squad + 0x54) != 1) continue;
            Guest g(c);
            g.arg(0, squad), g.call(0x161E00);
            std::fprintf(stderr, "[falls] the commander, squad %u\n", i);
        }
    }
    static const char *line = std::getenv("DW4_GUARD_LINE");  // DW4_GUARD_LINE=<picture>: a bodyguard of the original says his fourth line
    if (line && frame_count() >= std::strtoull(line, nullptr, 10)) {
        line = nullptr;
        Guest g(c);
        st32(g.scratch, 0x00000306), g.arg(0, g.scratch), g.call(0x1A2820);
        std::fprintf(stderr, "[falls] the line of a bodyguard was asked for\n");
    }
    static const char *spec = std::getenv("DW4_FALLS");
    static bool done = false;
    unsigned long long at = 0;
    int often = 0;
    if (!spec || done || std::sscanf(spec, "%llu:%d", &at, &often) != 2 || frame_count() < at) return;
    std::vector<std::uint32_t> who;
    for (std::uint32_t i = 0; i < people(); ++i)
        if (const std::uint32_t record = ld32(character(i) + 0x19C), squad = ld32(member_record(i)); is_squad(squad) && record < 300 && ld8(squad + 0x4E) == 1) who.push_back(i);
    if (who.empty()) return;
    done = true;
    std::map<std::uint32_t, int> types;
    int none = 0;
    Guest g(c);
    for (int n = 0; n < often; ++n) {
        std::vector<std::uint32_t> before;
        for (std::uint32_t i = 0; i < kBoxCount; ++i) before.push_back(ld32(kBoxes + i * kBoxSize + 0x3C0));
        g.arg(0, who[static_cast<std::size_t>(n) % who.size()]), g.call(0x1BFAB0);
        int left = 0;
        for (std::uint32_t i = 0; i < kBoxCount; ++i) {
            const std::uint32_t box = kBoxes + i * kBoxSize, type = ld16(box + 0x3CC);
            if (before[i] || !ld32(box + 0x3C0)) continue;
            ++left, ++types[type < kFirstType ? type : kFirstType + g_lying[type - kFirstType].what];
            st32(box + 0x3C0, 0);
            if (type >= kFirstType || type == 0x16) g.arg(0, type - kItemTypes), g.arg(1, ld8(0x55B850)), g.call(0x1B85C0);
        }
        none += left != 1;
    }
    std::fprintf(stderr, "[falls] %d officers, %d times: not one thing %d times;", static_cast<int>(who.size()), often, none);
    for (const auto &[type, n] : types) std::fprintf(stderr, " %s %X: %d", type >= kFirstType ? "ours" : "type", type >= kFirstType ? type - kFirstType : type, n);
    std::fprintf(stderr, "\n");
}

// 0x1B85C0: a1 has taken the box with the item a0. One of ours?
std::uint32_t taken(Cpu &c) {
    const std::uint32_t type = c.r[4].w[0] + kItemTypes;
    if (type < kFirstType || type >= kFirstType + kTypes) return 0;
    Lying &l = g_lying[type - kFirstType];
    if (l.what == Lying::arm) gear::take(c, l.w, "found:");
    else if (l.what == Lying::item) gear::take(c, l.i, "found:");
    else take(c, l.what == Lying::weapon ? l.w : roll(0, false), "found:");  // the battle goes on after it was saved: what was in it is not known any more
    l = {};
    return c.r[31].w[0] | kReturn;
}

// ---------------------------------------------------------------- what two weapons become, for dw4ce_gear.cpp too

int bonus_count(const Weapon &w) { return static_cast<int>(std::count_if(std::begin(w.bonus), std::end(w.bonus), [](const Bonus &b) { return b.kind < kBonusKinds; })); }
int place_for(const Weapon &base, const Bonus &b) {
    for (int i = 0; i < 4; ++i)
        if (base.bonus[i].kind == b.kind) return i;
    for (int i = 0; i < 4; ++i)
        if (base.bonus[i].kind >= kBonusKinds) return i;
    return -1;
}
void put_bonus(Weapon &w, const Bonus &b, int place) {
    Bonus &to = w.bonus[place];
    if (to.kind == b.kind) to.level = static_cast<std::uint8_t>(std::min<int>(std::max(to.level, b.level) + 1, 19));
    else to = b;
}
static std::uint32_t g_changes = 0;
std::uint32_t changes() { return g_changes; }
void changed() { ++g_changes; }

// ---------------------------------------------------------------- the page

namespace {

enum Step { closed, choosing, feeding, picking, placing, asking, throwing };
enum Order { newest, strongest, by_kind, orders };
struct Page {
    Step step = closed;
    std::uint32_t player = 0;
    int row = 0, top = 0, order = newest;
    std::uint32_t base = 0, fed = 0;  // combined: into which, and what is given up for it
    int from = 0, to = 0;             // which bonus of it, and in which place of the other
    std::vector<Weapon> list;         // what is shown; the first is his own plain one while he chooses
    int kept_row = 0, kept_top = 0, still = 0;
} g_page;

constexpr int kRows = 11, kRowHeight = 22, kX = 40, kY = 112, kWidth = 304, kPanelX = 0x170, kPanelY = 0x78;
constexpr std::uint32_t kPressed = 0x362D18, kRepeated = 0x362D1C;
constexpr std::uint32_t kPictures = 0x4844C0, kPictureSize = 0x150, kPictureOf = 0x144;

bool given_to(std::uint32_t who, std::uint32_t id) { const auto it = g_given.find(who); return it != g_given.end() && it->second == id; }
bool given(std::uint32_t id) { return force::lent(id) || std::any_of(g_given.begin(), g_given.end(), [id](const auto &p) { return p.second == id; }); }
std::uint32_t me() { return person(player_number(g_page.player)); }

void make_list() {
    Page &p = g_page;
    p.list = g_all;
    if (p.step != choosing) std::erase_if(p.list, [&](const Weapon &w) { return w.id == p.base || given(w.id); });
    std::stable_sort(p.list.begin(), p.list.end(), [&](const Weapon &a, const Weapon &b) {
        if (p.order == strongest && a.worth() != b.worth()) return a.worth() > b.worth();
        if (p.order == by_kind && a.kind != b.kind) return a.kind < b.kind;
        if (p.order == by_kind && a.level != b.level) return a.level > b.level;
        return a.id > b.id;
    });
    if (p.step == choosing) {
        Weapon own;
        own.kind = static_cast<std::uint8_t>(own_kind(player_number(p.player)));
        p.list.insert(p.list.begin(), own);
    }
    p.row = std::clamp(p.row, 0, std::max<int>(static_cast<int>(p.list.size()) - 1, 0));
    p.top = std::clamp(p.top, std::max(0, p.row - kRows + 1), p.row);
}

const Weapon &shown() {
    static const Weapon none{};
    const Page &p = g_page;
    if (p.step == placing)
        if (const Weapon *w = find(p.base)) return *w;
    if (p.step == picking || p.step == asking || p.step == throwing)
        if (const Weapon *w = find(p.fed)) return *w;
    return p.list.empty() ? none : p.list[static_cast<std::size_t>(p.row)];
}

const char *g_help = nullptr;  // the text for the line at the bottom
void help(const Cpu &c) {
    static constexpr const char *kLines[] = {"", "\x1bMGSelect  \x1bMAEquip  \x1bMDCombine  \x1bMJDiscard  \x1bMCSort  \x1bMBBack", "\x1bMGSelect  \x1bMAGive up  \x1bMCSort  \x1bMBBack", "\x1bMGSelect  \x1bMAEnter  \x1bMBBack",
                                             "\x1bMGSelect  \x1bMAReplace  \x1bMBBack", "\x1bMACombine  \x1bMBBack", "\x1bMADiscard  \x1bMBBack"};
    g_help = kLines[g_page.step];
    Guest g(c);
    g.arg(0, 0), g.arg(1, 0xFFFE), g.arg(2, 1), g.call(0x1B0660);
    g_help = nullptr;
}

void sound(const Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(0x19A800);
}

void go(const Cpu &c, Step step) {
    g_page.step = step;
    help(c);
}

// The bonus is put on the other one: a better one of its kind makes the better of both one step better, else it takes its place
void combine(const Cpu &c) {
    Page &p = g_page;
    const Weapon *base = find(p.base), *fed = find(p.fed);
    if (!base || !fed) return;
    Weapon w = *base;
    if (!bonus_count(*fed)) {
        w.extra = static_cast<std::uint8_t>(std::min<int>(w.extra + 1, kMostExtra));
    } else {
        put_bonus(w, fed->bonus[p.from], p.to);
    }
    w.is_new = 0;
    std::erase_if(g_all, [&](const Weapon &x) { return x.id == p.fed; });
    for (Weapon &x : g_all)
        if (x.id == p.base) x = w;
    changed(), told(c, "combined:", w);
    save();
}

void seen(std::uint32_t id) {
    for (Weapon &w : g_all)
        if (w.id == id) w.is_new = 0;
}

// The buttons. False: the page is left, the game's own way
bool buttons(const Cpu &c) {
    Page &p = g_page;
    const std::uint32_t shift = (p.player & 1) * 16, pressed = ld32(kPressed) >> shift & 0xFFFF, repeated = ld32(kRepeated) >> shift & 0xFFFF;
    const auto no = [&] { sound(c, 7); };
    if (p.step == choosing || p.step == feeding) {
        const int n = static_cast<int>(p.list.size()), was = p.row;
        if (n && repeated & 0x50) p.row = (p.row + (repeated & 0x40 ? 1 : n - 1)) % n;
        else if (n && repeated & 0xA0) p.row = std::clamp(p.row + (repeated & 0x20 ? kRows : -kRows), 0, n - 1);
        if (p.row != was) {
            if (p.step == choosing) seen(p.list[static_cast<std::size_t>(was)].id), p.list[static_cast<std::size_t>(was)].is_new = 0;
            p.top = std::clamp(p.top, std::max(0, p.row - kRows + 1), p.row), p.still = 0;
            return sound(c, 0), true;
        }
        if (pressed & 0x2000) {  // another order; the cursor stays with its weapon
            const std::uint32_t id = p.list.empty() ? 0 : shown().id;
            p.order = (p.order + 1) % orders;
            make_list();
            for (std::size_t i = 0; i < p.list.size(); ++i)
                if (p.list[i].id == id) p.row = static_cast<int>(i);
            make_list();
            return sound(c, 0), true;
        }
    }
    switch (p.step) {
    case choosing:
        if (pressed & 0x1000) return false;
        if (pressed & 0x4000) {
            const std::uint32_t id = shown().id;
            if (given_to(me(), id) || (!id && !g_given.count(me()))) return no(), true;
            if (id) g_given[me()] = id;
            else g_given.erase(me());
            seen(id);
            make_list(), save();
            return sound(c, 3), true;
        }
        if (pressed & 0x8000) {
            if (!shown().id) return no(), true;
            p.base = shown().id, p.kept_row = p.row, p.kept_top = p.top, p.row = p.top = 0;
            p.step = feeding, make_list();
            if (p.list.empty()) {
                p.step = choosing, p.row = p.kept_row, p.top = p.kept_top, make_list();
                return no(), true;
            }
            return go(c, feeding), sound(c, 3), true;
        }
        if (pressed & 0x800) {  // thrown away: nothing that somebody has
            if (!shown().id || given(shown().id)) return no(), true;
            p.base = 0, p.fed = shown().id;
            return go(c, throwing), sound(c, 3), true;
        }
        return true;
    case throwing:
        if (pressed & 0x1000) return go(c, choosing), sound(c, 4), true;
        if (pressed & 0x4000) {
            if (const Weapon *w = find(p.fed)) told(c, "thrown away:", *w);
            std::erase_if(g_all, [&](const Weapon &w) { return w.id == p.fed; });
            p.step = choosing, make_list(), save();
            return go(c, choosing), sound(c, 5), true;
        }
        return true;
    case feeding:
        if (pressed & 0x1000) {
            p.step = choosing, p.row = p.kept_row, p.top = p.kept_top, make_list();
            return go(c, choosing), sound(c, 4), true;
        }
        if (pressed & 0x4000) {
            const Weapon *base = find(p.base);
            p.fed = shown().id, p.from = 0;
            if (!bonus_count(shown())) {  // it has nothing but its iron
                if (!base || base->extra >= kMostExtra) return no(), true;
                return go(c, asking), sound(c, 3), true;
            }
            return go(c, picking), sound(c, 3), true;
        }
        return true;
    case picking: {
        const int n = bonus_count(shown());
        if (repeated & 0x50 && n > 1) return p.from = (p.from + (repeated & 0x40 ? 1 : n - 1)) % n, sound(c, 0), true;
        if (pressed & 0x1000) return go(c, feeding), sound(c, 4), true;
        if (pressed & 0x4000) {
            const Weapon *base = find(p.base);
            const int to = base ? place_for(*base, shown().bonus[p.from]) : 0;
            p.to = std::max(to, 0);
            return go(c, to < 0 ? placing : asking), sound(c, 3), true;
        }
        return true;
    }
    case placing:
        if (repeated & 0x50) return p.to = (p.to + (repeated & 0x40 ? 1 : 3)) % 4, sound(c, 0), true;
        if (pressed & 0x1000) return go(c, picking), sound(c, 4), true;
        if (pressed & 0x4000) return go(c, asking), sound(c, 3), true;
        return true;
    case asking:
        if (pressed & 0x1000) return go(c, bonus_count(shown()) ? picking : feeding), sound(c, 4), true;
        if (pressed & 0x4000) {
            combine(c);
            p.step = choosing, p.row = p.kept_row, p.top = p.kept_top, make_list();
            for (std::size_t i = 0; i < p.list.size(); ++i)
                if (p.list[i].id == p.base) p.row = static_cast<int>(i);
            make_list();
            return go(c, choosing), sound(c, 5), true;
        }
        return true;
    default: return true;
    }
}

}  // namespace

// 0x24ACC0: WEAPON INFO is opened, a0 the player
std::uint32_t page_opens(Cpu &c) {
    g_page = {};
    if (!on() || !known(own_kind(player_number(c.r[4].w[0] & 1)))) return 0;
    load();
    g_page.player = c.r[4].w[0] & 1, g_page.step = choosing;
    make_list();
    for (std::size_t i = 1; i < g_page.list.size(); ++i)
        if (given_to(me(), g_page.list[i].id)) g_page.row = static_cast<int>(i);
    make_list();
    return 0;
}

// 0x24AD08: once a picture, before the page looks at the buttons
std::uint32_t page_input(Cpu &c) {
    Page &p = g_page;
    if (p.step == closed) return 0;
    if (!p.still) help(c);
    ++p.still;
    if (p.still > 1 && !buttons(c)) {
        p.step = closed;
        return 0;
    }
    // The picture of the weapon, once the cursor rests. It comes from the disc: the game waits in there
    const Weapon &w = shown();
    const std::uint32_t name = w.level == 10 ? 4 : w.level / 3;
    if (p.still > 6 && ld32(kPictures + p.player * kPictureSize + kPictureOf) != w.kind * 5u + name) {
        set(c.r[4], p.player), set(c.r[5], w.kind), set(c.r[6], name), set(c.r[31], 0x24AD08);
        return ENTER(0x152F90);
    }
    return ENTER(0x24AD60);
}

std::uint32_t page_leaves(Cpu &) {  // 0x24AD70
    g_page.step = closed;
    return 0;
}

// 0x1B068C, before dw4ce_officer_list.cpp's: the text for the line at the bottom goes into a3
bool help_text(Cpu &c) {
    if (force::help_text(c)) return true;
    if (!g_help) return false;
    std::uint32_t i = 0;
    for (; g_help[i]; ++i) st8(kText + i, static_cast<std::uint8_t>(g_help[i]));
    st8(kText + i, 0);
    set(c.r[7], kText);
    return true;
}

namespace {
constexpr std::uint32_t kPanel = 0x5DC7A0, kPanelQuads = 0x478, kPanelState = 0x5E0F20, kSprite = 0x90;
bool g_holds_panel = false;  // the game has made it, but it does not go into the drawing list yet

// One more reference in the drawing list, by the game's own routine: at this place of the picture something may still be open in it
void put(const Cpu &c, std::uint32_t at, std::uint32_t quads) {
    Guest g(c);
    g.arg(0, draw::draw_list()), g.arg(1, at), g.arg(2, quads), g.arg(3, 0), g.arg(4, 0), g.arg(5, 0), g.call(0x102DC0);
}

void hide(std::uint32_t first, int count) {
    for (int i = 0; i < count; ++i) st64(first + i * kSprite + 0x88, ld64(first + i * kSprite + 0x78));
}
void raise(std::uint32_t first, int count, int by) {
    const std::uint32_t d = draw::screen_y(by) - draw::screen_y(0);
    for (int i = 0; i < count; ++i)
        for (const std::uint32_t at : {0x78u, 0x88u}) st16(first + i * kSprite + at + 2, static_cast<std::uint16_t>(ld16(first + i * kSprite + at + 2) - d));
}

// The panel of one weapon, made by the game and then without the two lines about experience
void draw_panel(const Cpu &c, const Weapon &w) {
    constexpr int kUp = 40;
    const int lines = bonus_count(w), x = static_cast<int>(ld32(kPanelState + 12)), y = static_cast<int>(ld32(kPanelState + 16)) - 0x38;
    const std::uint32_t kind = ld32(kPanelState + 8);
    Guest g(c);
    st32(kPanelState + 8, w.kind);
    g_holds_panel = true;
    {
        const AsBest as(w);
        g.call(0x23B6E0);
    }
    g_holds_panel = false;
    st32(kPanelState + 8, kind);
    const auto say = [&](std::uint32_t at, int digits, int px, int py, int pw, const std::string &s) {
        for (std::size_t i = 0; i <= s.size(); ++i) st8(kText + 0x100 + static_cast<std::uint32_t>(i), i < s.size() ? static_cast<std::uint8_t>(s[i]) : 0);
        const std::uint32_t args[] = {at, static_cast<std::uint32_t>(digits), static_cast<std::uint32_t>(px), static_cast<std::uint32_t>(py), 0xFFC0, static_cast<std::uint32_t>(pw), 0x10, kText + 0x100};
        for (int i = 0; i < 8; ++i) g.arg(i, args[i]);
        g.call(0x153720);
    };
    char level[8];
    std::snprintf(level, sizeof level, "%2d", w.level + 1);
    say(0x5DD020, 2, x + 0x88, y + 0x90, 0x10, level);
    hide(0x5DDA40, 1), hide(0x5DDAD0, 5), hide(0x5DDDA0, 1), hide(0x5DDE30, 5);
    raise(0x5DE100, 1, kUp), raise(0x5DE190, 3, kUp), raise(0x5DE340, 1, kUp), raise(0x5DE3D0, 1, kUp);
    int line = 0;
    for (int i = 0; i < 4; ++i) {
        const std::uint32_t name = 0x5DE460 + i * 0x900, icon = 0x5E0860 + i * 0x90, digits = 0x5E0AA0 + i * 0x120;
        if (w.bonus[i].kind < kBonusKinds) raise(name, 16, kUp), raise(icon, 1, kUp), raise(digits, 2, kUp), ++line;
        else hide(name, 16), hide(icon, 1), hide(digits, 2);
    }
    const std::uint32_t frame[] = {0x5DC7B0, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 0xFFC0, 0xA8, static_cast<std::uint32_t>(0x148 - kUp - (4 - lines) * 0x14), 0x20, 0x20};
    for (int i = 0; i < 8; ++i) g.arg(i, frame[i]);
    g.call(0x1548C0);
    // the picture of another weapon is not shown while its own is on its way
    if (g_page.step != closed && ld32(kPictures + g_page.player * kPictureSize + kPictureOf) != w.kind * 5u + (w.level == 10 ? 4u : w.level / 3u)) hide(0x5DCF00, 1);
    g.arg(0, draw::draw_list()), g.arg(1, kPanel), g.arg(2, kPanelQuads), g.call(0x21E6C0);
}

// A piece the game makes in our memory and puts into its drawing list: the blue glow behind a line, and the dark window
void glow(const Cpu &c, std::uint32_t at, int x, int y, int w, int h, std::uint32_t strength, std::uint32_t z = 0xFFC0) {
    Guest g(c);
    g.arg(0, at), g.arg(1, 9), g.arg(2, 1), g.call(0x132C20);
    g.arg(0, at + 16), g.call(0x153D20);
    const std::uint32_t args[] = {at + 16, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), z, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), strength, 0};
    for (int i = 0; i < 8; ++i) g.arg(i, args[i]);
    g.call(0x153DA0);
    put(c, at, 10);
}
void window(const Cpu &c, std::uint32_t at, int x, int y, int w, int h, std::uint32_t z = 0xFFC0) {
    Guest g(c);
    g.arg(0, at), g.arg(1, 9 * 13), g.arg(2, 1), g.call(0x132C20);
    g.arg(0, at + 16), g.call(0x154780);
    const std::uint32_t args[] = {at + 16, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), z, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 0x20, 0x20};
    for (int i = 0; i < 8; ++i) g.arg(i, args[i]);
    g.call(0x1548C0);
    put(c, at, 1 + 9 * 13);
}
int width_of(const std::string &s) {
    int w = 0;
    for (const char ch : s) w += draw::advance(ch);
    return w;
}
}  // namespace

}  // namespace dw4ce::loot
// the same pieces for dw4ce_force.cpp
namespace dw4ce::pieces {
using namespace ps2;
void put(const Cpu &c, std::uint32_t at, std::uint32_t quads) { loot::put(c, at, quads); }
void glow(const Cpu &c, std::uint32_t at, int x, int y, int w, int h, std::uint32_t strength, std::uint32_t z) { loot::glow(c, at, x, y, w, h, strength, z); }
void window(const Cpu &c, std::uint32_t at, int x, int y, int w, int h, std::uint32_t z) { loot::window(c, at, x, y, w, h, z); }
int width_of(const std::string &s) { return loot::width_of(s); }
}
namespace dw4ce::loot {

// 0x23B6E0: the panel of a weapon is drawn, wherever it is
std::uint32_t panel_drawn(Cpu &c) {
    if (g_shown || ld32(kPanelState) == 6 || !on()) return 0;
    const std::uint32_t player = ld32(kPanelState + 4) & 1;
    if (g_page.step != closed) {
        if (!g_page.list.empty()) draw_panel(c, shown());
        return c.r[31].w[0] | kReturn;
    }
    Weapon w;
    if (!weapon_of(player_number(player), w)) return 0;
    draw_panel(c, w);
    return c.r[31].w[0] | kReturn;
}

// 0x21E6C0: a packet goes into the drawing list as it is now, a copy of it
std::uint32_t packet_sent(Cpu &c) { return force::overview_sent(c), g_holds_panel && c.r[5].w[0] == kPanel ? c.r[31].w[0] | kReturn : 0; }

// 0x23E340: the values of a player's character with what he wears, for the bars of the briefing
std::uint32_t values_wanted(Cpu &c) {
    if (g_shown || !on()) return 0;
    Weapon w;
    if (!weapon_of(player_number(c.r[4].w[0] & 1), w)) return 0;
    Guest g(c);
    const AsBest as(w);
    c.r[2].sd[0] = static_cast<std::int32_t>(g.call(0x23E340));
    return c.r[31].w[0] | kReturn;
}

// 0x21D420, right behind the panel: the list beside it
std::uint32_t page_drawn(Cpu &c) {
    const Page &p = g_page;
    if (p.step == closed) return force::page_drawn(c), 0;
    using namespace draw;
    const std::uint32_t mine = kPackets + (ld32(kBuffer) & 1) * kPacketRoom;
    const int rows = std::min<int>(kRows, static_cast<int>(p.list.size()) - p.top);
    constexpr int kFoot = 24;
    window(c, mine, kX, kY, kWidth, kRows * kRowHeight + 12 + kFoot);
    const bool in_list = p.step == choosing || p.step == feeding, his_list = p.step == choosing || p.step == throwing;
    if (rows > 0) glow(c, mine + 0x800, kX + 4, kY + 5 + (p.row - p.top) * kRowHeight, kWidth - 8, kRowHeight, in_list ? 0x80 : 0x38);
    if (p.step == picking || p.step == placing) {
        // the line of the panel the bonus stands in: they lie 20 apart, empty ones left out
        const int y = static_cast<int>(ld32(kPanelState + 16)) - 0x38 + 0xF4 - 40;
        glow(c, mine + 0x900, static_cast<int>(ld32(kPanelState + 12)) - 14, y + (p.step == picking ? p.from : p.to) * 20 - 1, 0xC0, 20, 0x80);
    }
    Packet t(mine + 0x1000);
    constexpr int kZ = 0xFFC0;
    constexpr std::uint32_t kPlain = 0x808080, kGold = 0x40A0C0, kBlue = 0xC09060, kGrey = 0x505050;
    for (int i = 0; i < rows; ++i) {
        const Weapon &w = p.list[static_cast<std::size_t>(p.top + i)];
        const int y = kY + 6 + i * kRowHeight;
        const bool his = w.id ? given_to(me(), w.id) : !g_given.count(me());
        const std::uint32_t colour = his_list && his ? kGold : w.level >= 9 ? kBlue : in_list && p.top + i == p.row ? 0xE0E0E0 : kPlain;
        if (his_list && his) text(t, "E", kX + 10, y, 20, 0x80, kZ, kGold);
        else if (w.is_new) text(t, "!", kX + 14, y, 20, 0x80, kZ, kBlue);
        const std::string level = "Lv" + std::to_string(w.level + 1);
        line(t, name_of(c, w), kX + 28, y, 252 - 28 - 8 - width_of(level), 0x80, kZ, colour);
        text(t, level, kX + 252 - width_of(level), y, 80, 0x80, kZ, colour);
        for (int k = 0, n = bonus_count(w); k < n; ++k) field(t, {kX + 260 + k * 9, y + 5, 6, 10}, w.bonus[k].level >= 13 ? kGold : 0x906030, 0x80, kZ);
    }
    const int foot = kY + 8 + kRows * kRowHeight;
    static constexpr const char *kOrders[orders] = {"Newest", "Strongest", "Type"};
    const Weapon *base = find(p.base);
    if (his_list) text(t, std::string("Sorted by: ") + kOrders[p.order], kX + 12, foot, 200, 0x80, kZ, kGrey);
    else if (base) text(t, "For " + name_of(c, *base), kX + 12, foot, 220, 0x80, kZ, kGold);
    // the longest names leave no room for how many there are, then only the number of the row
    std::string count = std::to_string(p.list.empty() ? 0 : p.row + 1);
    const std::string all = count + " / " + std::to_string(p.list.size());
    if (his_list || !base || width_of("For " + name_of(c, *base)) + width_of(all) + 40 <= kWidth) count = all;
    text(t, count, kX + kWidth - 12 - width_of(count), foot, 100, 0x80, kZ, kGrey);
    put(c, t.start, t.close());
    if (p.step == throwing) {
        const int x = kX + 10, y = 190, wide = 284;
        window(c, mine + 0xC000, x, y, wide, 80);
        window(c, mine + 0xC800, x, y, wide, 80);
        Packet q(mine + 0xD000);
        text(q, name_of(c, shown()) + "\nis thrown away for good.", x + 14, y + 18, wide - 24, 0x80, kZ);
        put(c, q.start, q.close());
    }
    if (p.step == asking && base) {
        const Weapon &fed = shown();
        std::string what;
        if (!bonus_count(fed)) what = name_of(c, *base) + "\nPower +1";
        else {
            const Bonus &b = fed.bonus[p.from], &to = base->bonus[p.to];
            what = name_of(c, *base) + "\n";
            if (to.kind == b.kind) what += bonus_name(c, b) + "  Lv" + std::to_string(to.level + 1) + " > Lv" + std::to_string(std::min<int>(std::max(to.level, b.level) + 1, 19) + 1);
            else if (to.kind < kBonusKinds) what += bonus_name(c, to) + " > " + bonus_name(c, b);
            else what += bonus_name(c, b) + "  Lv" + std::to_string(b.level + 1);
        }
        const int x = kX + 10, y = 180, wide = 284;
        window(c, mine + 0xC000, x, y, wide, 108);
        window(c, mine + 0xC800, x, y, wide, 108);
        Packet q(mine + 0xD000);
        text(q, what + "\n" + name_of(c, fed) + " is given up.", x + 14, y + 18, wide - 24, 0x80, kZ);
        put(c, q.start, q.close());
    }
    return 0;
}

// ---------------------------------------------------------------- after the battle

// 0x631A30, the results: the page of the weapon's experience, one after the other for both players. There is none
std::uint32_t experience_page(Cpu &c) {
    if (ld32(0x631A30) != 0x27BDFF70u) return 0;
    if (!g_results.open) dw2::won(), force::battle_won(), gear::battle_over();
    if (!on()) return 0;
    const std::uint32_t p = c.r[4].w[0] & 1;
    // what the game's own conditions have given: 0x46E674 is a byte for it, bit 0 the 10th weapon, bit 1 the 11th
    if (const std::uint32_t won = ld8(player_at(p) + 0x1A4) & 3; won && !g_results.open && !settings().rare_loot) {
        Weapon w;
        if (weapon_of(player_number(p), w)) {
            const bool best = won & 2;
            Weapon n;
            n.kind = w.kind, n.level = best ? 10 : 9;
            const std::uint32_t row = ld32(kTable) + (n.kind * kLevels + n.level) * kRow + kBonuses;
            for (std::uint32_t i = 0; i < 4; ++i)
                if (ld8(row + i * 2) < kBonusKinds) n.bonus[i] = {ld8(row + i * 2), ld8(row + i * 2 + 1)};
            take(c, n, "won:");
        }
    }
    if ((g_found.empty() || g_results.done) && guest(p)) return 0;  // the game's own page
    if (g_found.empty() || g_results.done) return set(c.r[2], 0), c.r[31].w[0] | kReturn;
    // The loop of the page, turned round: every picture is made by 0x637090, which comes back to the beginning of this routine
    Results &r = g_results;
    Guest g(c);
    if (!r.open) {
        r = {}, r.open = true, r.back = c.r[31].w[0], r.player = p;
        std::stable_sort(g_found.begin(), g_found.end(), [](const Found &a, const Found &b) { return a.worth > b.worth; });
        g.arg(0, 2), g.arg(1, 1), g.call(0x627900);
        std::fprintf(stderr, "[loot] %u things to be shown behind this battle\n", static_cast<unsigned>(g_found.size()));
    }
    const std::uint32_t pressed = ld32(kPressed) | ld32(kPressed) >> 16, repeated = ld32(kRepeated) | ld32(kRepeated) >> 16;
    const bool broken = ld32(g.call(0x637290) + 0x2C9E4) != 0;
    if (r.step == 0 && g.call(0x627960) == 1) {
        r.step = 1, sound(c, 1);
        g.arg(0, 1), g.arg(1, 0xFFFE), g.arg(2, 0), g.call(0x1B0660);
    } else if (r.step == 1) {
        const int most = static_cast<int>(g_found.size()) - 1, row = std::clamp(r.row + (repeated & 0x40 ? 1 : repeated & 0x10 ? -1 : 0), 0, most);
        if (row != r.row) r.row = row, sound(c, 0);
        r.top = std::clamp(r.top, r.row - kRows + 1, r.row);
        if (pressed & 0x4000) {
            r.step = 2, sound(c, 4);
            g.arg(0, 0), g.call(0x1B0A00);
            g.arg(0, 2), g.arg(1, 0), g.call(0x627900);
        }
    } else if (r.step == 2 && g.call(0x627960) == 3) r.step = 3;
    if (broken || r.step == 3) {
        r.open = false, r.done = true, g_found.clear();
        if (!broken && guest(p)) return c.r[31].sd[0] = static_cast<std::int32_t>(r.back), 0;
        set(c.r[2], broken ? 1 : 0);
        return r.back | kReturn;
    }
    c.r[4].sd[0] = static_cast<std::int32_t>(r.player), c.r[31].sd[0] = 0x631A30;
    return ENTER_RES(0x637090);
}

// 0x632CA0: what that page shows
std::uint32_t found_drawn(Cpu &c) {
    const Results &r = g_results;
    if (!r.open || ld32(0x632CA0) == 0) return 0;
    if (r.step != 1 || g_found.empty()) return c.r[31].w[0] | kReturn;
    using namespace draw;
    constexpr int kZ = 0xFFC0, kLeft = 28, kTop = 104, kSecond = 340;
    constexpr std::uint32_t kPlain = 0x808080, kGold = 0x40A0C0, kBlue = 0xC09060, kGrey = 0x505050;
    const std::uint32_t mine = kPackets + (ld32(kBuffer) & 1) * kPacketRoom;
    const int rows = std::min<int>(kRows, static_cast<int>(g_found.size()) - r.top);
    const Found &w = g_found[static_cast<std::size_t>(r.row)];
    window(c, mine, kLeft, kTop, kWidth, kRows * kRowHeight + 36);
    window(c, mine + 0x800, kSecond, kTop, 270, w.items ? 100 : 6 * kRowHeight + 16);
    glow(c, mine + 0x1000, kLeft + 4, kTop + 5 + (r.row - r.top) * kRowHeight, kWidth - 8, kRowHeight, 0x80);
    Packet t(mine + 0x1800);
    for (int i = 0; i < rows; ++i) {
        const Found &o = g_found[static_cast<std::size_t>(r.top + i)];
        const int y = kTop + 6 + i * kRowHeight;
        const std::uint32_t colour = o.rare ? kBlue : r.top + i == r.row ? 0xE0E0E0 : kPlain;
        line(t, o.name, kLeft + 16, y, 232 - 16 - 8 - width_of(o.level), 0x80, kZ, colour);
        text(t, o.level, kLeft + 232 - width_of(o.level), y, 80, 0x80, kZ, colour);
        for (std::size_t k = 0; k < o.bars.size(); ++k) field(t, {kLeft + 238 + static_cast<int>(k) * 8, y + 5, 6, 10}, o.bars[k] >= 13 ? kGold : 0x906030, 0x80, kZ);
    }
    const std::string count = std::to_string(r.row + 1) + " / " + std::to_string(g_found.size());
    text(t, "Found", kLeft + 16, kTop + 8 + kRows * kRowHeight, 200, 0x80, kZ, kGold);
    text(t, count, kLeft + kWidth - 12 - width_of(count), kTop + 8 + kRows * kRowHeight, 100, 0x80, kZ, kGrey);
    if (w.items) {
        // As the box of the character on the page before: name, how many items, and a line with a number. Out of the game's picture of numbers and small things (0x39C0,
        // each kind with colours of its own), "K.O.s" out of the words of these pages (0x2960)
        constexpr std::uint64_t kDigits = 0x8007E206294439C0ull, kSmall = 0x8007E826294439C0ull, kIcon = 0x8007E8A6294439C0ull, kWords = 0x4007AC0621412960ull;
        constexpr int kEnd = kSecond + 246;
        const auto number = [&](int right, int y, const std::string &s) {
            for (std::size_t i = 0; i < s.size(); ++i) {
                const int d = s[i] - '0';
                sprite(t, kDigits, {d % 8 * 16, 32 + d / 8 * 16, 16, 16}, {right - 16 * static_cast<int>(s.size() - i), y, 16, 16}, 0x80, kZ);
            }
        };
        line(t, w.name, kSecond + 24, kTop + 10, 222, 0x80, kZ, kPlain);
        sprite(t, kIcon, {664, 168, 24, 24}, {kEnd - 56, kTop + 32, 24, 24}, 0x80, kZ);
        sprite(t, kSmall, {1000, 96, 16, 16}, {kEnd - 32, kTop + 40, 16, 16}, 0x80, kZ);
        number(kEnd, kTop + 40, std::to_string(w.items));
        sprite(t, kWords, {0, 0, 80, 24}, {kSecond + 24, kTop + 60, 80, 24}, 0x80, kZ);
        number(kEnd, kTop + 64, std::to_string(w.kills));
    }
    for (std::size_t i = 0; i < w.lines.size() && i < 6; ++i) {
        const auto &[what, much] = w.lines[i];
        const int y = kTop + 8 + static_cast<int>(i) * kRowHeight;
        line(t, what, kSecond + 16, y, 238 - 8 - width_of(much), 0x80, kZ, kPlain), text(t, much, kSecond + 254 - width_of(much), y, 100, 0x80, kZ, kPlain);
    }
    put(c, t.start, t.close());
    return c.r[31].w[0] | kReturn;
}

void forget() {
    g_results = {};
    g_changed[0] = g_changed[1] = {};
    g_page.step = closed;
}

// DW4_LOOT_GIVE=<n>: so many weapons to begin with, for tests
void every_frame() {
    static const char *boxes = std::getenv("DW4_LOOT_BOXES");  // for tests: which boxes come and go, and where
    for (std::uint32_t i = 0; boxes && i < kBoxCount; ++i) {
        static std::uint32_t was[kBoxCount] = {};
        const std::uint32_t box = kBoxes + i * kBoxSize, now = ld32(box + 0x3C0) ? ld16(box + 0x3CC) + 1 : 0;
        if (now != was[i]) std::fprintf(stderr, "[box] %llu: place %u, %s item %u at %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), i, now ? "new" : "gone", (now ? now : was[i]) - 1, static_cast<double>(std::bit_cast<float>(ld32(box + 0x3B0))), static_cast<double>(std::bit_cast<float>(ld32(box + 0x3B8))));
        was[i] = now;
    }
    static const char *words = std::getenv("DW4_SET_AT");  // for tests: <picture>:<address>:<word>[,<address>:<word>...] (hexadecimal), written once at that picture (DW4_POKE holds them from the start)
    if (words && frame_count() == std::strtoull(words, nullptr, 10))
        for (const char *p = std::strchr(words, ':'); p; p = std::strchr(p + 1, ',')) {
            unsigned at = 0, word = 0;
            if (std::sscanf(p + 1, "%x:%x", &at, &word) == 2) std::fprintf(stderr, "[loot] %X was %X and is %X\n", at, ld32(at), word), st32(at, word);
        }
    static const char *give = std::getenv("DW4_LOOT_GIVE");
    static bool done = false;
    if (done || !give || !on() || !ld32(kRecordCount)) return;
    done = true;
    load();
    for (int i = 0; i < std::atoi(give); ++i) {
        Weapon w = roll(0, i % 4 == 0);
        w.id = g_next++, w.is_new = i % 5 == 0;
        g_all.push_back(w);
    }
    save();
}

}  // namespace dw4ce::loot
