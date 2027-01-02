// The soldiers of Samurai Warriors: Xtreme Legends in the player's squads: ashigaru, archers, muskets, monks, all its kinds of ninjas and the giants.
//
// They come from the player's own disc (mods/build_sw1_guards.py, sw1_guards.bin). To the game they are ordinary soldiers: a record, a body, a row of moves and plain files, with numbers behind
// the ends of its tables. The table of moves had no room behind it, so it lies in our memory now (kStyleRows; the instructions are in mods/limits.txt). Their weapons are parts of their bodies, so
// the game draws none for them. Which squads there are, and who may have them, stands in dw4ce_force.cpp.
#include "dw4ce_swguards.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#define ENTER(address) address##u  // an address in the middle of a routine that a hook goes on from (see dw4ce.cpp)

namespace dw4ce::swguards {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u, kMagic = 0x47315753, kVersion = 1, kFirstFile = 0x7600, kMostFiles = 0x200, kSectors = 0xFD0000;
constexpr std::uint32_t kStyleSize = 20, kGameStyles = 68, kMostStyles = 200, kCopies = 2, kReach = 48;
constexpr std::uint32_t kBodyBytes = 52 + kinds::kSwingSize + kReach;  // of a body in the file: its 25 files, whether anything of him swings, and how, what his weapon covers
constexpr std::uint16_t kNothing = 0xAC9;  // no file: as the file and Xtreme Legends say it
constexpr std::uint32_t kMostRecords = kFirstRecord + men * kCopies;

// Where the tables lie that have their rows, and what else is not the same in the two games. Empires has all of it in a piece of its own: the 19 have moved its tables of moves and bodies already
// (dw5::records_in_empires), and there is room behind them
struct Home {
    std::uint32_t records, record_size, all;                   // the pointer to the records, their size, where they are with ours
    std::uint32_t attack, skill, weapon;                       // in a record; defence is behind attack
    std::uint32_t styles, bodies, swings, swing, game_swings, swings_before;  // swing: the pointer to them
    std::uint32_t files_at, game_files, hulls, reaches, reach_table;
    std::uint32_t made_from, held;                             // 0x1CEA80: from where somebody gets his weapon when he is made; where he has what it covers
    std::uint32_t smoke;
    std::uint16_t nothing;
};
constexpr std::uint32_t kXlAt = own::kSoldiers.at, kEmpiresAt = own::kSoldiersOfEmpires.at;
constexpr Home kXl{0x362678, 24, own::kGuests.at + 0x1000, 8, 17, 21, kStyleRows, kinds::kRows, kinds::kSwing, 0x362AF8, kinds::kGameSwings, 88, kXlAt + 0x1000, 0x453320, kXlAt + 0x2000, kXlAt + 0x3800, 0x31B3A0, 0x1CEA80, 0x3860, 0x23E740, kNothing};
constexpr Home kEmpires{0x3C80F4, 26, kEmpiresAt + 0x4000, 10, 19, 22, own::kStylesOfEmpires, own::kBodiesOfEmpires, own::kSwingsOfEmpires, 0x3C84DC, 171, 96, kEmpiresAt + 0x1000, 0x4B9AA0, kEmpiresAt + 0x2000, own::kReachesOfEmpires,
                        0x37E7C0, 0x1CD024, 0x38E0, 0x23C6F0, 0x82B};
const Home &home() { return running() == Game::Empires ? kEmpires : kXl; }
static_assert(kStyleRows == own::kSoldiers.at && kMostStyles * kStyleSize <= 0x1000 && kMostFiles * 8 <= 0x1000 && kXlAt + 0x3800 + kMostStyles * 4 <= own::kSoldiers.end);
static_assert(kEmpiresAt + 0x4000 + kMostRecords * 26 <= own::kBodiesOfEmpires && own::kBodiesOfEmpires + 160 * kinds::kRowSize <= own::kSwingsOfEmpires && own::kSwingsOfEmpires + (96 + 160 + dw5::kOfSw1) * kinds::kSwingSize <= own::kSoldiersOfEmpires.end);
static_assert(kFirstRecord == dw5::kRecord + dw5::kMen && kFirstBody == dw5::kFirstBody + dw5::kOfSw1);

// Made after which soldier of DW4's (what the record says beside this), the looks and the moves in the order of build_sw1_guards.py (BODIES, STYLES), attack and defence and the skill. Those
// three are their own of Samurai Warriors; attack and defence come to DW4's scale by what the plain infantry has in both (36 and 32 there, 28 and 24 here)
struct Kind {
    std::uint16_t like;
    std::uint8_t body, style, attack, defence, skill;
    enum Sort { other, musketeer };
    constexpr Sort kind() const { return style == 9 || style == 10 ? musketeer : other; }
};
// The giants are stronger than there (50 and 32): they strike seldom, and are to be worth as much as a Juggernaut is
constexpr Kind kMen[men] = {
    {321, 0, 0, 36, 32, 5}, {322, 2, 3, 36, 32, 5}, {325, 1, 1, 38, 34, 8}, {326, 3, 4, 38, 34, 8},            // infantry, sergeants
    {332, 4, 7, 36, 28, 4}, {333, 5, 7, 38, 32, 8}, {334, 6, 9, 40, 28, 2}, {335, 7, 9, 44, 30, 8},            // archers, muskets
    {322, 8, 3, 34, 26, 3}, {342, 9, 2, 36, 32, 6}, {342, 10, 6, 38, 34, 6}, {343, 9, 2, 38, 34, 8}, {343, 10, 6, 40, 36, 8},  // peasants, lady guards
    {321, 11, 11, 40, 30, 5}, {325, 11, 11, 42, 32, 8}, {321, 11, 11, 40, 34, 7}, {342, 12, 11, 40, 34, 7},    // spies, the ninjas of the clans
    {323, 13, 5, 36, 32, 6}, {327, 14, 5, 38, 34, 8}, {334, 15, 9, 42, 28, 2}, {335, 16, 10, 44, 32, 2},       // monks
    {325, 17, 12, 100, 57, 13}, {325, 18, 13, 34, 34, 13}, {325, 19, 14, 42, 36, 13}, {325, 20, 15, 40, 30, 13}, {333, 21, 8, 50, 38, 13}, {335, 22, 10, 54, 40, 13},  // those of the castles
    {325, 23, 1, 40, 38, 8}, {326, 24, 4, 40, 38, 8}, {326, 3, 3, 40, 46, 7},                                  // captains, the reserve
    {304, 25, 16, 32, 41, 13}, {304, 26, 17, 32, 41, 13}, {304, 27, 16, 30, 40, 13}, {304, 28, 17, 30, 40, 13}, {304, 29, 16, 28, 39, 13}, {304, 30, 17, 28, 39, 13},  // officers
    {304, 31, 17, 35, 44, 13}, {304, 32, 17, 33, 43, 13}, {304, 33, 16, 31, 42, 13}, {304, 34, 17, 34, 44, 13}, {304, 35, 17, 34, 44, 13}, {304, 36, 17, 34, 44, 13},
    // the 19: as strong as the character of DW4 each of them is made after, as when a player has them
    {0, 37, 18, 0, 0, 0}, {1, 38, 19, 0, 0, 0}, {11, 39, 20, 0, 0, 0}, {14, 40, 21, 0, 0, 0}, {5, 41, 22, 0, 0, 0}, {16, 42, 23, 0, 0, 0}, {37, 43, 24, 0, 0, 0}, {30, 44, 25, 0, 0, 0},
    {13, 45, 26, 0, 0, 0}, {19, 46, 27, 0, 0, 0}, {10, 47, 28, 0, 0, 0}, {18, 48, 29, 0, 0, 0}, {29, 49, 30, 0, 0, 0}, {25, 50, 31, 0, 0, 0}, {6, 51, 32, 0, 0, 0}, {26, 52, 33, 0, 0, 0},
    {15, 53, 34, 0, 0, 0}, {2, 54, 35, 0, 0, 0}, {21, 55, 36, 0, 0, 0},
};
// The same soldier in Empires: 27 records for each colour there, and none of a woman with a sword
constexpr std::uint32_t in_empires(std::uint32_t record) {
    switch (record) {
    case 321: case 342: return 324;
    case 322: return 325;
    case 323: return 326;
    case 325: case 343: return 328;
    case 326: return 329;
    case 327: return 330;
    case 332: return 335;
    case 333: return 336;
    case 334: return 337;
    case 335: return 338;
    case 304: return 321;
    default: return record;
    }
}
std::uint32_t like(std::uint32_t man) { return running() == Game::Empires ? in_empires(kMen[man].like) : kMen[man].like; }
std::uint32_t first_style() { return running() == Game::Empires ? kFirstStyle + dw5::kOfSw1 : kFirstStyle; }  // there the 19 have the first ones (dw4ce_dw5.cpp)
std::uint32_t record_at(std::uint32_t n) { return home().all + n * home().record_size; }
constexpr std::uint8_t scaled(std::uint32_t v) { return static_cast<std::uint8_t>((v * 7 + 4) / 9); }
// Our armies are blue, red, green, purple, gray and yellow; the sets of colours there are red, violet, white, blue, green and brown
constexpr std::uint8_t kColours[6] = {3, 0, 4, 1, 2, 5};

struct File {
    std::uint32_t head[8] = {};         // magic, version, first file, files, first body, bodies, first row of moves, rows
    std::vector<std::uint8_t> bodies, styles;
    std::vector<std::uint32_t> places;  // sector and size
};
const File &theirs() {
    static const File file = [] {
        File f;
        std::vector<std::uint8_t> all;
        if (std::FILE *in = os::open(g_options.game_dir + "/sw1_guards.bin", "rb")) {
            std::fseek(in, 0, SEEK_END), all.resize(static_cast<std::size_t>(std::ftell(in))), std::fseek(in, 0, SEEK_SET);
            if (std::fread(all.data(), 1, all.size(), in) != all.size()) all.clear();
            std::fclose(in);
        }
        if (all.size() < sizeof f.head) return f;
        std::memcpy(f.head, all.data(), sizeof f.head);
        const auto &h = f.head;
        const std::size_t bodies = sizeof f.head, styles = bodies + h[5] * kBodyBytes, places = styles + h[7] * kStyleSize;
        if (h[0] != kMagic || h[1] != kVersion || h[2] != kFirstFile || h[3] > kMostFiles || h[4] != kFirstBody || h[6] != kFirstStyle || h[5] > 60 || h[7] > 130 || all.size() < places + h[3] * 8) {
            std::fprintf(stderr, "[soldiers] sw1_guards.bin is not what this version needs\n");
            return File{};
        }
        const auto at = [&](std::size_t i) { return all.begin() + static_cast<std::ptrdiff_t>(i); };
        f.bodies.assign(at(bodies), at(styles)), f.styles.assign(at(styles), at(places));
        f.places.resize(h[3] * 2), std::memcpy(f.places.data(), all.data() + places, h[3] * 8);
        std::fprintf(stderr, "[soldiers] those of Samurai Warriors are here: %u bodies, %u kinds of moves\n", h[5], h[7]);
        disc::add_extra(kSectors, std::move(all));
        return f;
    }();
    return file;
}
float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void put(std::uint32_t at, const std::uint8_t *from, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) st8(at + static_cast<std::uint32_t>(i), from[i]);
}
std::uint8_t g_worn[men][kCopies];  // whose colours each copy of a record has in this battle, one more than the army's number

}  // namespace

bool here() { return running() != Game::Other && dw5::on() && !theirs().places.empty() && ld32(home().records) == home().all; }
bool is(std::uint32_t record) { return record - kFirstRecord < men * kCopies && here(); }

// DW4_MOVES=1: which moves from 150 on everybody of the player's side with a record from 300 on has made, and how often each began
void tell_moves() {
    static const bool on = std::getenv("DW4_MOVES") != nullptr;
    if (!on || running() == Game::Other || !ld32(home().records)) return;
    static std::map<std::pair<std::uint32_t, std::uint32_t>, int> begun;
    static std::vector<std::uint32_t> before(1024);
    for (std::uint32_t i = 1; i < people() && i < before.size(); ++i) {
        const std::uint32_t r = ld32(character(i) + 0x19C), m = ld16(character(i) + 0x40);
        if (ld8(character(i) + 0x1AE) == 0xFF || r < 300 || r > 0x400) continue;
        if (m != before[i] && m >= 60) ++begun[{r, m}];
        before[i] = m;
    }
    if (frame_count() % 900 != 0) return;
    std::uint32_t last = 0;
    for (const auto &[k, n] : begun) {
        if (k.first != last) std::fprintf(stderr, "%s[moves] %llu: record %u:", last ? "\n" : "", static_cast<unsigned long long>(frame_count()), last = k.first);
        std::fprintf(stderr, " %u x%d", k.second, n);
    }
    std::fprintf(stderr, "\n");
}

// One of theirs by turns, of a list "<frame>:<every>:<man>+<man>..."; since: how many pictures ago his turn began
std::uint32_t by_turns(const char *spec, std::uint32_t &since) {
    unsigned long long from = 0;
    unsigned every = 0;
    int used = 0;
    if (!spec || std::sscanf(spec, "%llu:%u:%n", &from, &every, &used) < 2 || frame_count() < from || !every || !here()) return 0;
    std::vector<std::uint32_t> who;
    for (const char *s = spec + used; *s; ++s) {
        char *end = nullptr;
        who.push_back(static_cast<std::uint32_t>(std::strtoul(s, &end, 10)));
        if (!*(s = end)) break;
    }
    const std::uint64_t turn = (frame_count() - from) / every;
    since = static_cast<std::uint32_t>((frame_count() - from) % every);
    const std::uint32_t man = who.empty() ? 0 : who[turn % who.size()];
    std::uint32_t n = static_cast<std::uint32_t>(turn / std::max<std::size_t>(who.size(), 1)) % 3;  // another of them each time round
    for (int pass = 0; pass < 2; ++pass, n = 0)
        for (std::uint32_t i = 1; i < people(); ++i)
            if (const std::uint32_t r = ld32(character(i) + 0x19C) - kFirstRecord; r < men * kCopies && r % men == man && static_cast<std::int16_t>(ld16(character(i) + 0x1DE)) > 0 && ld8(character(i) + 0x1AE) != 0xFF && !n--) return character(i);
    return 0;
}
bool shown(std::uint32_t &at) {
    tell_moves();
    static const char *spec = std::getenv("DW4_SHOW");
    std::uint32_t since = 0;
    at = by_turns(spec, since);
    return at && since < 2;
}
// DW4_FILM=<frame>:<every>:<man>+<man>...: the picture shows one of them after the other, from before him (DW4_FILM_FAR, 420)
bool film(std::uint32_t view) {
    static const char *spec = std::getenv("DW4_FILM");
    static const float far = std::getenv("DW4_FILM_FAR") ? static_cast<float>(std::atof(std::getenv("DW4_FILM_FAR"))) : 420;
    std::uint32_t since = 0;
    static std::uint32_t man = 0;
    const std::uint32_t one = by_turns(spec, since);
    if (!one) return false;
    if (since < 2 || !man) man = one;
    const float way = ldf(man + 0x84) + 0.5f, x = ldf(man) + std::sin(way) * far, z = ldf(man + 8) + std::cos(way) * far, up = far * 0.35f;
    const auto put_f = [](std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); };
    put_f(view + 0x30, x), put_f(view + 0x34, ldf(man + 4) - 90 - up), put_f(view + 0x38, z);
    put_f(view + 0x20, -std::atan2(up, far) - 0.2f), put_f(view + 0x24, std::remainder(way + 3.14159265f, 6.2831853f));
    return true;
}

void tables(bool anew) {
    if (ld16(kStyleRows + 8) && !anew) return;
    std::uint32_t used = 0;
    for (std::uint32_t i = own::kSoldiers.at; i < own::kSoldiers.end; i += 4) used += ld32(i) != 0;
    if (used) std::fprintf(stderr, "[memory] the place of the soldiers of Samurai Warriors was NOT empty: %u words\n", used);
    for (std::uint32_t i = 0; i < kGameStyles * kStyleSize; i += 4) st32(kStyleRows + i, ld32(0x31CE50 + i));
}

void records() {
    const Home &w = home();
    if (!dw5::on() || theirs().places.empty()) return;
    if (running() == Game::Empires) {  // its table has no room behind it: a copy
        const std::uint32_t was = ld32(w.records);
        if (!was) return;
        for (std::uint32_t i = 0; i < kFirstRecord * w.record_size; ++i) st8(w.all + i, ld8(was + i));
        st32(w.records, w.all);
    }
    if (!here()) return;
    const File &f = theirs();
    const auto plain = [&](std::uint32_t at, std::uint32_t n) {  // numbers of files; what says "none" is another one in Empires
        for (std::uint32_t i = 0; i < n; i += 2)
            if (ld16(at + i) == kNothing) st16(at + i, w.nothing);
    };
    for (std::uint32_t i = 0; i < f.head[7]; ++i) {
        const std::uint32_t at = w.styles + (first_style() + i) * kStyleSize;
        put(at, f.styles.data() + i * kStyleSize, kStyleSize), plain(at + 8, 12);
        st8(at + 4, static_cast<std::uint8_t>(first_style() + i)), st8(at + 5, static_cast<std::uint8_t>(first_style() + i));
    }
    for (std::uint32_t k = 0; k < men; ++k)
        for (std::uint32_t copy = 0; copy < kCopies; ++copy) {
            const Kind &m = kMen[k];
            const std::uint32_t at = record_at(kFirstRecord + copy * men + k), from = record_at(like(k)), style = first_style() + m.style;
            for (std::uint32_t i = 0; i < w.record_size; ++i) st8(at + i, ld8(from + i));
            st8(at + 4, static_cast<std::uint8_t>(kFirstBody + m.body)), st8(at + 6, static_cast<std::uint8_t>(style));
            if (m.style < 18) {  // of what sort he is, as the game's own says it: bodies have other numbers in Empires, and its sergeants two files more (they ride, and duel)
                const std::uint32_t to = w.styles + style * kStyleSize, his = w.styles + ld8(from + 6) * kStyleSize;
                for (const std::uint32_t i : {0u, 1u, 2u, 3u, 6u, 7u}) st8(to + i, ld8(his + i));
                for (const std::uint32_t i : {16u, 18u})
                    if (ld16(to + i) == w.nothing) st16(to + i, ld16(his + i));
            }
            else st8(w.styles + style * kStyleSize + 3, static_cast<std::uint8_t>(kFirstBody + m.body));
            static const char *as = std::getenv("DW4_SOLDIER_AS");  // tests: m with the moves, b with the body of the soldier of DW4's they are made after
            if (as && std::strchr(as, 'm')) st8(at + 6, ld8(from + 6));
            if (as && std::strchr(as, 'b')) st8(at + 4, ld8(from + 4));
            if (m.attack) st8(at + w.attack, scaled(m.attack)), st8(at + w.attack + 1, scaled(m.defence)), st8(at + w.skill, m.skill);
            if (k >= first_officer && k < first_famous) st8(at + w.weapon, static_cast<std::uint8_t>(m.style == 16 ? 0x2C : 0x2D));  // sword or spear
        }
    for (std::uint32_t i = 0; i < f.head[5]; ++i) {
        const std::uint32_t at = w.bodies + (kFirstBody + i) * kinds::kRowSize;
        put(at, f.bodies.data() + i * kBodyBytes, kinds::kRowSize), plain(at, kinds::kRowSize);
        put(w.hulls + i * kReach, f.bodies.data() + i * kBodyBytes + 52 + kinds::kSwingSize, kReach);
    }
    for (std::uint32_t i = 0; i < f.head[3]; ++i) st32(w.files_at + i * 8, kSectors + f.places[i * 2]), st32(w.files_at + i * 8 + 4, f.places[i * 2 + 1]);
}

bool file(std::uint32_t &number) {
    const std::uint32_t n = (number & 0xFFFF) - kFirstFile;
    if (n >= kMostFiles || running() == Game::Other || n >= theirs().places.size() / 2) return false;
    number = (home().files_at - home().game_files) / 8 + n;
    return true;
}

// Nothing of the soldiers swings, as with DW4's own: their rows are those of its infantry, the officers have theirs; in the copy of that table that has room (dw4ce_figures.cpp, dw4ce_dw5.cpp)
void battle() {
    std::memset(g_worn, 0, sizeof g_worn);
    const Home &w = home();
    const std::uint32_t was = ld32(w.swing);
    if (!here() || !was) return;
    if (was != w.swings) {
        for (std::uint32_t i = 0; i < w.game_swings * kinds::kSwingSize; i += 4) st32(w.swings + i, ld32(was + i));
        st32(w.swing, w.swings);
    }
    const std::uint32_t like_body = ld8(record_at(like(infantry_sword)) + 4);  // (52 in Empires; with the row of 48, an officer there, joints were moved that they do not have)
    const auto row = [&](std::uint32_t body) { return w.swings + (w.swings_before + body) * kinds::kSwingSize; };
    for (std::uint32_t b = 0; b < theirs().head[5]; ++b)
        if (const std::uint8_t *his = theirs().bodies.data() + b * kBodyBytes; his[50]) put(row(kFirstBody + b), his + 52, kinds::kSwingSize);
        else for (std::uint32_t i = 0; i < kinds::kSwingSize; i += 4) st32(row(kFirstBody + b) + i, ld32(row(like_body) + i));
}
std::uint32_t record(std::uint32_t man, std::uint32_t army) {
    std::uint32_t copy = 0;  // two players may have different colours; more than two there are not
    while (copy + 1 < kCopies && g_worn[man][copy] && g_worn[man][copy] != army + 1) ++copy;
    g_worn[man][copy] = static_cast<std::uint8_t>(army + 1);
    const std::uint32_t n = kFirstRecord + copy * men + man;
    st8(record_at(n) + 5, man < first_officer + 6 ? kColours[army % 6] : 0);  // (the picture of a general or of one of the 19 has one set of colours)
    return n;
}

// 0x1DE1C0, a0 who: his weapon is to be drawn. It is a part of his body
std::uint32_t weapon_of_whom(Cpu &c) {
    const std::uint32_t who = c.r[4].w[0] & 0xFFFF;
    return who < people() && is(ld32(character(who) + 0x19C)) ? c.r[31].w[0] | kReturn : 0;
}

// 0x1CF0BC, a1 what is drawn of somebody who has just got his weapon (at his making s4 is who): what it covers for a blow. DW4's own would stand out of his hand another way: the hands of the two
// games are turned differently, so two blows of thirty met somebody
std::uint32_t weapon_given(Cpu &c) {
    const std::uint32_t who = c.r[20].w[0], body = c.r[5].w[0];
    if (c.r[31].w[0] != home().made_from || who >= people()) return 0;
    const std::uint32_t record = ld32(character(who) + 0x19C);
    if (!is(record)) return 0;
    const std::uint32_t at = home().hulls + kMen[(record - kFirstRecord) % men].body * kReach;
    st32(body + home().held, at), st32(body + home().held + 4, at + kReach / 2);
    return 0;
}

// 0x1F3214, v1 four times the number of his kind of moves, v0 that number: from how far the computer strikes with them is read next. The game's table (0x31B3A0) ends before ours: what stands there made them
// walk into everybody before they struck (6 blows where DW4's swordsmen had 103). Samurai Warriors has it by the weapon (0x312750); the giants, who have none, as far as their arms go, and bombs fly
constexpr std::uint16_t kFrom[] = {130, 130, 130, 180, 180, 200, 200, 0, 0, 0, 0, 130, 180, 260, 150, 420, 130, 180,  // in the order of STYLES of build_sw1_guards.py
                                   250, 270, 170, 170, 250, 170, 170, 170, 130, 130, 130, 150, 130, 130, 190, 250, 130, 250, 130};  // Yukimura to Ina
std::uint32_t reach_asked(Cpu &c) {
    const std::uint32_t style = c.r[2].w[0];
    if (style - first_style() >= std::size(kFrom) || !here()) return 0;
    st32(home().reaches + 4 * style, std::bit_cast<std::uint32_t>(static_cast<float>(kFrom[style - first_style()])));
    c.r[3].sd[0] = static_cast<std::int32_t>(home().reaches + 4 * style - home().reach_table);
    return 0;
}

// 0x1E37F8, s1 an arrow or a bolt in the air. What comes out of a musket is not to be seen; its smoke is, where it begins
std::uint32_t bolt_drawn(Cpu &c) {
    const std::uint32_t it = c.r[17].w[0], who = ld32(it + 0x4C);
    if (ld8(it + 0x5A) != 0x10 || who >= people()) return 0;
    const std::uint32_t record = ld32(character(who) + 0x19C);
    if (!is(record) || kMen[(record - kFirstRecord) % men].kind() != Kind::musketeer) return 0;
    if (ld16(it + 0x50) == 1) {
        static const char *test = std::getenv("DW4_SMOKE");
        static const std::uint32_t smoke = test ? static_cast<std::uint32_t>(std::strtoul(test, nullptr, 16)) : home().smoke;
        Guest g(c);
        for (std::uint32_t i = 0; i < 16; i += 4) st32(g.scratch + i, ld32(it + 0x20 + i));
        g.arg(0, g.scratch), g.call(smoke);
    }
    return running() == Game::Empires ? empires::kBoltOver : ENTER(0x1E4488);
}

}  // namespace dw4ce::swguards
