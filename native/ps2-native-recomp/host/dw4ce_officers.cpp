// All the officers of the three kingdoms, and the others, as playable characters.
//
// The game has 42 characters to play and four of one's own making, numbered 0 to 45; 46 is nobody. Everything it wants to know about one goes
// through a few small routines (the record of the officer, what has been saved for him, what was edited), so the other 242 officers need no more
// than answers from these for two numbers more: 47 is the officer the first player has chosen and 48 the one of the second. On the character
// select screen, where the numbers are words, kEach + a record number is that very officer.
//
// An officer record (24 bytes, 0x638844 on) is the same for everybody: +0 the number of the name, +3 voice, +4 body, +5 colours, +6 moves,
// +0x15 weapon. Some officers have two or three records with one name, for different armies (Ma Dai, Jia Xu); they are one person here.
//
// Where the player begins (0x1410E0): the game looks among the squads of his side for one that is led by his character and gives him that squad
// and its place; without one he gets the place all others get. It compares record numbers, so an officer only needs the record this battle has
// for him.
//
// What an officer has gained (24 bytes each, like the game's own) stands in the memory behind everything else the Complete Edition uses, so it is
// part of a saved state. The game's save block has no room for it: it goes into a file beside the memory card whenever the game packs its own
// data for the card, and comes back when the game takes data from the card or goes back to what was saved last.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guards.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::officers {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u;

constexpr std::uint32_t kPlayable = 42, kEdited = 4, kNobodyChosen = 46, kFirst = 47, kLast = 48;
constexpr std::uint32_t kRecords = 0x362678, kRecordCount = 0x36267C, kRecordSize = 24, kNames = 286;
constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerRecord = 0x196, kPlayerNumber = 0x19A;
constexpr std::uint32_t kSquadCounts = 0x3626A8, kSquadLists = 0x3626B0, kPlanLists = 0x3626A0;

// our own memory
constexpr std::uint32_t kOurs = 0x7E00000, kChosen = kOurs, kMark = kOurs + 0x10, kMarkValue = 0x4F574434;
constexpr std::uint32_t kGained = kOurs + 0x100, kGainedSize = 24;                    // by the number of the name
constexpr std::uint32_t kXtreme = kOurs + 0x16000;                                    // the same for the Xtreme mode, which keeps values of its own
constexpr std::uint32_t kRanks = kOurs + 0x20;                                        // the records of the officers in the rankings, 16 bit each
constexpr std::uint32_t kXtremePlays = kOurs + 0x14;                                  // the record of the officer who plays it, or kFileThere and the file of one made in OFFICER EDIT
constexpr std::uint32_t kFileThere = 0x8000;
constexpr std::uint32_t kLine = kOurs + 0xA0;                                          // what an officer says before a duel
constexpr std::uint32_t kEdit = kOurs + 0x2000, kEditSize = 64, kEditRecord = 0x18;  // by the record: what 0x13B780 has for an edited officer

// The force of each name from 42 on, numbered as the game numbers them: 0 Wei, 1 Wu, 2 Shu, 3 Dong Zhuo, 4 Lu Bu, 5 Yuan Shao, 6 the Yellow Turbans,
// 7 the Nanman, 8 none of these, - nobody to play. The three kingdoms and the others are the encyclopedia's; the squad lists of the 135 battles say the
// same for all but two, and those two go where they fight: Jia Xu to Wei, Liu Qi to Shu. For the others it is those lists alone: whose army he is in.
constexpr char kKingdoms[] =
#include "dw4ce_kingdoms.inc"
    ;
static_assert(sizeof kKingdoms == kNames - kPlayable + 1);

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t record_at(std::uint32_t record) { return ld32(kRecords) + record * kRecordSize; }
std::uint32_t player_at(std::uint32_t player) { return kPlayers + player * kPlayerSize; }
bool ours(std::uint32_t number) { return number == kFirst || number == kLast || number >= kEach; }

// What somebody has gained, by his record; those of dw4ce_dw5.cpp have places of their own
std::uint32_t gained_at(std::uint32_t record, bool xtreme = false) {
    return dw5::is(record) ? dw5::gained(record, xtreme) : (xtreme ? kXtreme : kGained) + ld16(record_at(record)) * kGainedSize;
}
bool known(std::uint32_t record) { return record < ld32(kRecordCount) || dw5::is(record); }

// The officer a number stands for
std::uint32_t record_of(std::uint32_t number) { return number >= kEach ? number - kEach : ld32(kChosen + (number - kFirst) * 4); }

// ---------------------------------------------------------------- what they begin with

// The game's 42 differ a little: strong ones have more life and attack, clever ones more Musou and defence. The records tell the two apart
// by the ones that lead with the sword and the ones that think (+0x12: 7), and by the larger or smaller share of their attacks they block (+8).
void beginning(std::uint32_t record, std::uint8_t *out, bool as_before = false) {
    const std::uint32_t at = record_at(record);
    struct Kind { std::uint8_t life, musou, attack, defence; };
    const Kind kind = ld8(at + 0x12) == 7 ? Kind{0x87, 0xA5, 0x2E, 0x36} : ld8(at + 8) < 0x20 ? Kind{0x9B, 0x91, 0x34, 0x30} : Kind{0x91, 0x9B, 0x31, 0x33};
    std::uint8_t own[4] = {kind.life, kind.musou, kind.attack, kind.defence};
    if (!as_before) begins_with(ld16(at), own);  // Empires says it for each of them
    const std::uint8_t values[kGainedSize] = {1, own[0], own[1], own[2], own[3], ld8(at + 0x15), 4, 0x2E, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29};
    std::memcpy(out, values, kGainedSize);
}

std::string file_path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".officers"; }

struct Header {
    char mark[4] = {'D', 'W', '4', 'O'};
    std::uint32_t version = 3, names = kNames, size = kGainedSize, xtreme = 0;  // the record of the officer who plays the Xtreme mode
};
using Ranks = std::array<std::uint16_t, kRankPlaces>;  // behind the rest, since version 3
constexpr std::uint32_t kRankMade = kOurs + 0x1C00, kRankMadeSize = 12;               // for those of the editor: the name, 8 letters, and the portrait
using RanksMade = std::array<std::uint8_t, kXtremePlaces * 2 + kAllPlaces * kRankMadeSize>;  // behind them, since 1.9, with the records of the Xtreme mode's; older versions do not look at it

void xtreme_begins() {
    for (std::uint32_t i = 0; i < kNames * kGainedSize; ++i) st8(kXtreme + i, ld8(kGained + i));
    for (std::uint32_t man = dw5::kRecord; man < dw5::kRecord + dw5::kMen; ++man)
        for (std::uint32_t i = 0; dw5::is(man) && i < kGainedSize; ++i) st8(gained_at(man, true) + i, ld8(gained_at(man) + i));
    st32(kXtremePlays, 0);
}

void fresh() {
    std::uint8_t one[kGainedSize];
    for (std::uint32_t name = 0; name < kNames; ++name) st32(kGained + name * kGainedSize, 0);
    for (std::uint32_t record = ld32(kRecordCount); record-- > 0;) {
        const std::uint32_t name = ld16(record_at(record));
        if (name >= kNames) continue;
        beginning(record, one);
        for (std::uint32_t i = 0; i < kGainedSize; ++i) st8(kGained + name * kGainedSize + i, one[i]);
    }
    for (std::uint32_t man = dw5::kRecord; man < dw5::kRecord + dw5::kMen; ++man) {
        if (!dw5::is(man)) continue;
        beginning(man, one);
        for (std::uint32_t i = 0; i < kGainedSize; ++i) st8(gained_at(man) + i, one[i]);
    }
    xtreme_begins();
    for (std::uint32_t i = 0; i < kAllPlaces; ++i) st16(kRanks + i * 2, 0);
    for (std::uint32_t i = 0; i < kAllPlaces * kRankMadeSize; ++i) st8(kRankMade + i, 0);
    st32(kMark, kMarkValue);
}

// What a file of 1.8.1 or before has of somebody who began with nothing, as all did on a new card (load) and ten always (begins_with): only what he has added.
// He gets his beginning below it
void made_good(std::uint32_t name, std::uint8_t *row) {
    std::uint8_t begins[kGainedSize];  // fresh() has just put it there
    for (std::uint32_t k = 0; k < kGainedSize; ++k) begins[k] = static_cast<std::uint8_t>(ld8(kGained + name * kGainedSize + k));
    static constexpr std::uint8_t kMost[5] = {0, 0xF0, 0xF0, 0x96, 0xD2};
    std::uint8_t none[4];
    if (std::all_of(row, row + kGainedSize, [](std::uint8_t v) { return !v; }) || (row[0] && (row[1] >= begins[1] || begins_with(name, none)))) return;
    std::uint8_t out[kGainedSize];
    std::memcpy(out, begins, kGainedSize);
    for (std::uint32_t k = 1; k < 5; ++k) out[k] = static_cast<std::uint8_t>(std::min<std::uint32_t>(begins[k] + row[k], kMost[k]));
    for (std::uint32_t k = row[0] ? 5 : 16; k < kGainedSize; ++k) out[k] = row[k];  // and what he knows of his weapon
    std::memcpy(row, out, kGainedSize);
}

void load() {
    // The game asks for the first time before it has its records. (Until 1.8.1 that counted: with a new card every officer was without life, Musou, attack and
    // defence until the next start, and what he had gained was not taken from the file then.)
    if (!ld32(kRecordCount)) return;
    fresh();
    dw5::load();
    std::FILE *f = file_path().empty() ? nullptr : os::open(file_path(), "rb");
    if (!f) return;
    Header h, want;
    std::vector<std::uint8_t> all(kNames * kGainedSize * 2);
    if (std::fread(&h, sizeof h, 1, f) == 1 && h.version == 2) want.version = 2;
    if (!std::memcmp(&h, &want, offsetof(Header, xtreme)) && std::fread(all.data(), all.size(), 1, f) == 1) {
        // Who has not gained anything yet has what an officer began with before Empires' values were known; he gets his own instead
        std::vector<std::uint8_t> before(kNames * kGainedSize);
        for (std::uint32_t record = ld32(kRecordCount); record-- > 0;)
            if (const std::uint32_t name = ld16(record_at(record)); name < kNames) beginning(record, before.data() + name * kGainedSize, true);
        for (std::uint32_t i = 0; i < kNames * 2; ++i)
            if (!std::memcmp(all.data() + i * kGainedSize, before.data() + i % kNames * kGainedSize, kGainedSize)) all[i * kGainedSize] = 0;
            else if (i % kNames >= kPlayable) made_good(i % kNames, all.data() + i * kGainedSize);
        for (std::uint32_t i = 0; i < all.size(); ++i)
            if (all[i / kGainedSize * kGainedSize]) st8(i < all.size() / 2 ? kGained + i : kXtreme + i - static_cast<std::uint32_t>(all.size() / 2), all[i]);
        if (h.xtreme < ld32(kRecordCount) || dw5::is(h.xtreme) || h.xtreme - kFileThere < edited::kShelf) st32(kXtremePlays, h.xtreme);
        Ranks ranks{};
        if (h.version >= 3 && std::fread(ranks.data(), sizeof ranks, 1, f) == 1) {
            RanksMade made_ones{};
            const bool known = std::fread(made_ones.data(), sizeof made_ones, 1, f) == 1;
            for (std::uint32_t i = 0; i < kRankPlaces; ++i) st16(kRanks + i * 2, ranks[i] < ld32(kRecordCount) || dw5::is(ranks[i]) || (known && ranks[i] == kMadeHere) ? ranks[i] : 0);
            for (std::uint32_t i = 0; known && i < kXtremePlaces * 2; ++i) st8(kRanks + kRankPlaces * 2 + i, made_ones[i]);
            for (std::uint32_t i = 0; known && i < kAllPlaces * kRankMadeSize; ++i) st8(kRankMade + i, made_ones[kXtremePlaces * 2 + i]);
        }
    }
    std::fclose(f);
    xtreme::gained_read();
    unique::gained();
}

void save() {
    if (file_path().empty() || ld32(kMark) != kMarkValue) return;
    dw5::save();
    std::vector<std::uint8_t> all(kNames * kGainedSize * 2);
    for (std::uint32_t i = 0; i < all.size() / 2; ++i) all[i] = ld8(kGained + i), all[all.size() / 2 + i] = ld8(kXtreme + i);
    Header h;
    h.xtreme = ld32(kXtremePlays);
    Ranks ranks;
    for (std::uint32_t i = 0; i < kRankPlaces; ++i) ranks[i] = ld16(kRanks + i * 2);
    RanksMade made_ones;
    for (std::uint32_t i = 0; i < sizeof made_ones; ++i)
        made_ones[i] = static_cast<std::uint8_t>(ld8(i < kXtremePlaces * 2 ? kRanks + kRankPlaces * 2 + i : kRankMade + i - kXtremePlaces * 2));
    std::vector<std::uint8_t> file(sizeof h + all.size() + sizeof ranks + sizeof made_ones);
    std::memcpy(file.data() + sizeof h + all.size() + sizeof ranks, made_ones.data(), sizeof made_ones);
    std::memcpy(file.data(), &h, sizeof h);
    std::memcpy(file.data() + sizeof h, all.data(), all.size());
    std::memcpy(file.data() + sizeof h + all.size(), ranks.data(), sizeof ranks);
    std::string why;
    if (!os::replace_file(file_path(), file.data(), file.size(), &why)) std::fprintf(stderr, "[officers] %s\n", why.c_str());
}

// ---------------------------------------------------------------- where he stands

// The squad of a side that is led by somebody of this name, -1 without one
int squad_led_by(std::uint32_t side, std::uint32_t name) {
    const std::uint32_t count = ld32(kSquadCounts + side * 4), list = ld32(kSquadLists + side * 4), plans = ld32(kPlanLists + side * 4);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t plan = ld8(list + i * 16);
        if (plan == 0xFF) continue;
        const std::uint32_t record = ld16(plans + plan * 12 + 2);
        if (record >= kPlayable && record < ld32(kRecordCount) - 8 && ld16(record_at(record)) == name) return static_cast<int>(i);
    }
    return -1;
}

}  // namespace

void gained_ready() {
    if (ld32(kMark) != kMarkValue) load();
}

std::uint32_t kingdom(std::uint32_t record) {
    const std::uint32_t of = force(record);
    return of == kNoForce ? 4u : std::min(of, 3u);
}
std::uint32_t force(std::uint32_t record) {
    if (dw5::is(record)) return dw5::force(record);
    if (record >= ld32(kRecordCount)) return kNoForce;
    const std::uint32_t name = ld16(record_at(record));
    return name < kPlayable || name >= kNames || kKingdoms[name - kPlayable] == '-' ? kNoForce : static_cast<std::uint32_t>(kKingdoms[name - kPlayable] - '0');
}

void choose(std::uint32_t player, std::uint32_t record) { st32(kChosen + player * 4, record); }
std::uint32_t chosen_by(std::uint32_t player) { return ld32(kChosen + player * 4); }

// ---------------------------------------------------------------- the routines everything asks. a0: the number; the result in v0

std::uint32_t record_wanted(Cpu &c) {  // 0x13DA70
    if (!ours(c.r[4].w[0])) return 0;
    set(c.r[2], record_of(c.r[4].w[0]));
    return c.r[31].w[0] | kReturn;
}

std::uint32_t gained_wanted(Cpu &c) {  // 0x13B7C0
    if (!ours(c.r[4].w[0])) return 0;
    if (ld32(kMark) != kMarkValue) load();
    set(c.r[2], gained_at(record_of(c.r[4].w[0])));
    return c.r[31].w[0] | kReturn;
}

std::uint32_t edited_wanted(Cpu &c) {  // 0x13B780, with the number less 42
    if (!ours(c.r[4].w[0] + kPlayable)) return 0;
    const std::uint32_t record = record_of(c.r[4].w[0] + kPlayable), at = kEdit + record * kEditSize;
    std::uint8_t first[kGainedSize];
    beginning(record, first);
    for (std::uint32_t i = 0; i < kGainedSize; ++i) st8(at + i, first[i]), st8(at + kEditRecord + i, ld8(record_at(record) + i));
    set(c.r[2], at);
    return c.r[31].w[0] | kReturn;
}

std::uint32_t force_wanted(Cpu &c) {  // 0x13D240
    if (!ours(c.r[4].w[0])) return 0;
    set(c.r[2], kingdom(record_of(c.r[4].w[0])));
    return c.r[31].w[0] | kReturn;
}

// `slti at, v0, 0x2e`: has this player a character?
std::uint32_t number_valid(Cpu &c, std::uint32_t next) {
    if (c.r[2].w[0] != kFirst && c.r[2].w[0] != kLast) return 0;
    set(c.r[1], 1);
    return next;
}
std::uint32_t valid_battle(Cpu &c) { return number_valid(c, ENTER(0x145E34)); }
std::uint32_t valid_mode(Cpu &c) { return number_valid(c, ENTER(0x14796C)); }
std::uint32_t valid_1f80(Cpu &c) { return number_valid(c, ENTER(0x1F80D4)); }
std::uint32_t valid_2493(Cpu &c) { return number_valid(c, ENTER(0x2493A4)); }
std::uint32_t valid_2cf3(Cpu &c) { return number_valid(c, ENTER(0x2CF3AC)); }
std::uint32_t valid_2eb5(Cpu &c) { return number_valid(c, 0); }

// The results after a battle, an overlay of their own: whose portrait is loaded, and whose record of the battle is made
std::uint32_t valid_portrait(Cpu &c) {  // 0x636BE8, the number is in a0
    if (ld32(0x636BE4) == 0x2881002Eu && ours(c.r[4].w[0])) set(c.r[1], 1);
    return 0;
}
std::uint32_t valid_results(Cpu &c) { return ld32(0x63746C) == 0x2841002Eu ? number_valid(c, 0) : 0u; }  // 0x637470

// ---------------------------------------------------------------- into the battle

// a0 the player, a1 his number: his settings for the battle are about to be written
std::uint32_t player_set(Cpu &c) {  // 0x146000
    // DW4_OFFICER=<record>[,<record>] plays these officers whoever was chosen, for tests
    static const char *made = std::getenv("DW4_MADE");  // for tests: the first player is the created officer of this file, 1 to 52, whomever he chooses; the second one that of the next number
    if (made && *made && c.r[4].w[0] < 2) {
        char *end = nullptr;
        const std::uint32_t one = static_cast<std::uint32_t>(std::strtoul(made, &end, 10)), two = *end == ',' ? static_cast<std::uint32_t>(std::strtoul(end + 1, nullptr, 10)) : 0;
        if (const std::uint32_t file = c.r[4].w[0] ? two : one) set(c.r[5], kPlayable + edited::bring(c, c.r[4].w[0], file - 1));
    }
    static const char *test = std::getenv("DW4_OFFICER");
    if (test && *test && c.r[4].w[0] < 2) {
        char *end = nullptr;
        const std::uint32_t one = static_cast<std::uint32_t>(std::strtoul(test, &end, 10)), two = *end == ',' ? static_cast<std::uint32_t>(std::strtoul(end + 1, nullptr, 10)) : 0;
        if (const std::uint32_t record = c.r[4].w[0] ? two : one) choose(c.r[4].w[0], record), set(c.r[5], kFirst + c.r[4].w[0]);
    }
    return 0;
}

// a0 the player: where does he begin? The record this battle has for the officer, if he is there on this side
std::uint32_t place_wanted(Cpu &c) {  // 0x1410E0
    const std::uint32_t player = c.r[4].w[0], at = player_at(player);
    if (player > 1 || ld8(at + kPlayerNumber) != kFirst + player) return 0;
    const std::uint32_t side = ld8(at + 0x19C) & 1, record = ld16(at + kPlayerRecord);
    const int squad = squad_led_by(side, ld16(record_at(record)));
    if (squad >= 0) {
        const std::uint32_t there = ld16(ld32(kPlanLists + side * 4) + ld8(ld32(kSquadLists + side * 4) + squad * 16) * 12 + 2);
        st16(at + kPlayerRecord, static_cast<std::uint16_t>(there)), choose(player, there);
    }
    std::fprintf(stderr, "[officers] player %u is officer %u, squad %d of side %u\n", player + 1, static_cast<unsigned>(ld16(at + kPlayerRecord)), squad, side);
    return 0;
}

// Some battles have a squad set aside for the first player (s4), and one of the 42 who would be there anyway leaves the squad he has (0x141300).
// So do ours, and the place is the officer's own.
std::uint32_t place_aside(Cpu &c) {  // 0x1412CC: v0 his record
    if (ld8(player_at(0) + kPlayerNumber) != kFirst) return 0;
    const int squad = squad_led_by(0, ld16(record_at(c.r[2].w[0])));
    const std::uint32_t list = ld32(kSquadLists);
    if (squad >= 0 && static_cast<std::uint32_t>(squad) != c.r[20].w[0])
        for (std::uint32_t i = 1; i < 6; ++i) st8(list + c.r[20].w[0] * 16 + i, ld8(list + squad * 16 + i));
    set(c.r[1], 1);
    return ENTER(0x1412D0);
}

// The settings of both players have come back with a battle that was saved in the middle
std::uint32_t players_back(Cpu &) {  // 0x14647C
    for (std::uint32_t player = 0; player < 2; ++player)
        if (ld8(player_at(player) + kPlayerNumber) == kFirst + player) choose(player, ld16(player_at(player) + kPlayerRecord));
    return 0;
}

// "Continue" on the main menu shows who plays the battle that was saved in the middle: the number of the first player is 45 at most there and that
// of the second 46. Who an officer is stands in the settings of the players, which are saved with it (0x466568)
constexpr std::uint32_t kSavedPlayers = 0x466568;
std::uint32_t continue_who(Cpu &c, std::uint32_t player) {
    if (c.r[2].w[0] != kFirst + player) return edited::middle_goes_on(c, player, c.r[2].w[0]), 0;
    const std::uint32_t record = ld16(kSavedPlayers + player * kPlayerSize + kPlayerRecord);
    if (!ld32(kRecords) || !known(record)) return 0;
    choose(player, record);
    set(c.r[1], 1);
    return 0;
}
std::uint32_t continue_first(Cpu &c) { return continue_who(c, 0); }   // 0x1F63C4, the number is in v0
std::uint32_t continue_second(Cpu &c) { return continue_who(c, 1); }  // 0x1F63E8
std::uint32_t continue_shows(Cpu &c) {                                // 0x1F6830 the name, 0x1F6A80 the portrait: the number is in a0
    if (officer(c.r[4].w[0])) set(c.r[1], 1);
    return 0;
}

// ---------------------------------------------------------------- the Xtreme mode

// It copies what everybody has gained when it begins and goes on from there: a table for 46 behind the save block (0x4658A0), the values of the one
// who plays at +0x4B0 and his number at +0x4C9. An officer's place in the table is in our own memory.
std::uint32_t xtreme_place(std::uint32_t number) {
    if (ld32(kMark) != kMarkValue) load();
    return gained_at(record_of(number), true);
}
std::uint32_t xtreme_new(Cpu &) {  // 0x2D9340
    if (ld32(kMark) != kMarkValue) load();
    xtreme_begins();
    return 0;
}
// `sll v1, v1, 3`, then 0x4658A0 + v1 is the place in the table; s1 the number
std::uint32_t xtreme_table(Cpu &c) {  // 0x2D9498 he begins to play, 0x2D9740 back into the table
    if (c.r[17].w[0] < kPlayable + kEdited) {
        if (ld32(kMark) != kMarkValue) load();
        return st32(kXtremePlays, c.r[17].w[0] < kPlayable ? 0 : kFileThere | edited::file_at(c.r[17].w[0] - kPlayable)), 0;
    }
    if (!ours(c.r[17].w[0])) return 0;
    st32(kXtremePlays, record_of(c.r[17].w[0]));
    set(c.r[3], (xtreme_place(c.r[17].w[0]) - 0x4658A0) / 8);
    return 0;
}
std::uint32_t xtreme_of(Cpu &c) {  // 0x2D9FF0: a0 the number, the place in the table in v0
    if (!ours(c.r[4].w[0])) return 0;
    set(c.r[2], xtreme_place(c.r[4].w[0]));
    return c.r[31].w[0] | kReturn;
}
// What everybody brings to his first mission is in a table of 46. The officers bring what most have: 1000 gold and a unit of conscripts
std::uint32_t xtreme_start(Cpu &c) {  // 0x2EC210 the gold, 0x2EC1E0 the units
    if (ours(c.r[4].w[0])) set(c.r[4], 0);
    return 0;
}
// Who plays? After another mode, or from the card, the number stands for the officer of the Xtreme mode again
std::uint32_t xtreme_player(Cpu &c) {  // 0x2D9D30
    const std::uint32_t number = ld8(0x4658A0 + 0x4C9);
    if (number - kPlayable < kEdited) return edited::bring_back(c, number, xtreme_file()), 0;
    if (number != kFirst && number != kLast) return 0;
    if (ld32(kMark) != kMarkValue) load();
    if (const std::uint32_t record = ld32(kXtremePlays)) choose(number - kFirst, record);
    return 0;
}

// ---------------------------------------------------------------- for the versus screen and the rankings (dw4ce_officer_names.cpp)

bool officer(std::uint32_t number) { return number == kFirst || number == kLast; }
std::uint32_t xtreme_number() { return ld8(0x4658A0 + 0x4C9); }                                          // who plays the Xtreme mode: a character, an edited officer (42 on) or an officer (47)
std::uint32_t xtreme_record() { return officer(xtreme_number()) ? ld32(kXtremePlays) : 0; }  // which officer, 0: none
std::uint32_t xtreme_file() {  // which edited one, as dw4ce_edited.cpp notes it: 0x80 and the file; 0 when it is not known
    if (ld32(kMark) != kMarkValue) load();
    const std::uint32_t file = ld32(kXtremePlays) - kFileThere;
    return file < edited::kShelf ? 0x80 | file : 0;
}
// For the saves of the mode (dw4ce_xtreme.cpp)
static_assert(kXtremeKept >= kNames * kGainedSize + 4);
void xtreme_kept(std::uint8_t *to) {
    if (ld32(kMark) != kMarkValue) load();
    std::memset(to, 0, kXtremeKept);
    for (std::uint32_t i = 0; i < kNames * kGainedSize; ++i) to[4 + i] = static_cast<std::uint8_t>(ld8(kXtreme + i));
    const std::uint32_t who = ld32(kXtremePlays);
    std::memcpy(to, &who, 4);
}
void xtreme_keep(const std::uint8_t *from) {
    if (ld32(kMark) != kMarkValue) load();
    std::uint32_t who = 0;
    std::memcpy(&who, from, 4);
    st32(kXtremePlays, who < ld32(kRecordCount) || who - kFileThere < edited::kShelf ? who : 0);
    for (std::uint32_t i = 0; i < kNames * kGainedSize; ++i) st8(kXtreme + i, from[4 + i]);
}
std::uint32_t xtreme_file_of(const std::uint8_t *kept) {
    std::uint32_t who = 0;
    std::memcpy(&who, kept, 4);
    return who - kFileThere < edited::kShelf ? 0x80 | (who - kFileThere) : 0;
}
std::uint32_t record_of_player(std::uint32_t number) { return record_of(number); }
std::uint32_t name_of(std::uint32_t record) { return ld16(record_at(record)); }
std::uint32_t portrait_of(std::uint32_t record) {  // as 0x153160: those above 60 have the portrait 48
    if (const std::uint32_t own = looks::face_of(record)) return own;
    const std::uint32_t portrait = ld8(record_at(record) + 4);
    return portrait > 60 ? 48 : portrait;
}
std::uint32_t rank_record(std::uint32_t place) {
    if (ld32(kMark) != kMarkValue) load();
    return ld16(kRanks + place * 2);
}
void set_rank_record(std::uint32_t place, std::uint32_t record) {
    if (ld32(kMark) != kMarkValue) load();
    st16(kRanks + place * 2, static_cast<std::uint16_t>(record));
}
RankMade rank_made(std::uint32_t place) {
    if (ld32(kMark) != kMarkValue) load();
    RankMade out{{}, ld16(kRankMade + place * kRankMadeSize + 8)};
    for (std::uint32_t i = 0; i < 8; ++i) {
        const std::uint32_t c = ld8(kRankMade + place * kRankMadeSize + i);
        if (c < 0x20 || c >= 0x80) break;
        out.name += static_cast<char>(c);
    }
    return out;
}
void set_rank_made(std::uint32_t place, const RankMade &him) {
    if (ld32(kMark) != kMarkValue) load();
    for (std::uint32_t i = 0; i < 8; ++i) st8(kRankMade + place * kRankMadeSize + i, i < him.name.size() ? static_cast<std::uint8_t>(him.name[i]) : 0);
    st16(kRankMade + place * kRankMadeSize + 8, static_cast<std::uint16_t>(him.face));
}

// ---------------------------------------------------------------- voices

// Whom the voices belong to: 0 to 41 are the characters, 42 and 43 edited men and women, 44 to 49 all the officers. What an officer says in a battle
// is on the disc in his own voice, because he says it when nobody plays him, too. Three things are different for the one who is played:
//  - His cries when he attacks come from a file of his own, and there are only 44 of those. Everybody else's are in one file for all, with the
//    officers' voices (bank 10), but with a single cry for each. Empires has a file for each of the six voices, with all eleven cries, and a played
//    officer gets that one (dw4ce_officer_moves.cpp). Without it he takes the one cry from the file for all, and the edited man's file is loaded.
//  - What only the characters say has 44 lines for each occasion, one after another (what he thinks of his deeds in the Xtreme mode, for example): 44
//    would be the first character's line for the next occasion. The officers have none of these, so they say what the edited man says.
//  - The answer to a challenge, see below.
constexpr std::uint32_t kEditedMan = 42, kFirstVoice = 44, kVoices = 50, kOwnBanks = 0x3623B8, kBankOfAll = 10;
std::uint32_t voice_head(Cpu &c) {  // 0x171B80: a0 the kind of file, a1 the voice; the description of its sounds
    if (c.r[4].w[0] == 1 && dw5::speaks(c.r[5].w[0])) return dw5::cries(c, c.r[5].w[0], 0);
    if (c.r[4].w[0] == 1 && figures::tone_of(c.r[5].w[0])) return figures::tone_cries(c, c.r[5].w[0], 0);
    if (c.r[4].w[0] != 1 || c.r[5].w[0] < kFirstVoice) return 0;
    if (own_cries(c.r[5].w[0])) return cries_description(c, c.r[5].w[0]);
    set(c.r[5], kEditedMan);
    return 0;
}
std::uint32_t voice_sound(Cpu &c) {  // 0x1719A0: the sounds themselves, and (kind 6) what is said, by the number of the line
    constexpr std::uint32_t kLines = 6;
    if (c.r[4].w[0] == kLines && c.r[5].w[0] >= 9200) return c.r[5].w[0] >= 9500 ? dw5::line(c, c.r[5].w[0]) : figures::tone_line(c, c.r[5].w[0]);
    if (c.r[4].w[0] == kLines) return line_said(c.r[5].w[0]), 0;
    if (c.r[4].w[0] == 1 && dw5::speaks(c.r[5].w[0])) return dw5::cries(c, c.r[5].w[0], 1);
    if (c.r[4].w[0] == 1 && figures::tone_of(c.r[5].w[0])) return figures::tone_cries(c, c.r[5].w[0], 1);
    if (c.r[4].w[0] != 1 || c.r[5].w[0] < kFirstVoice) return 0;
    if (own_cries(c.r[5].w[0])) return cries_sound(c, c.r[5].w[0]);
    set(c.r[5], kEditedMan);
    return 0;
}
std::uint32_t own_line(Cpu &c) {  // 0x1FD350: a1 the occasion, a2 the voice
    if (c.r[6].w[0] >= kFirstVoice) set(c.r[6], kEditedMan);
    return 0;
}
// 0x182BE0: at says whether the voice (a2) has such lines, s2 is the record of the one who speaks. Only a character is asked otherwise. The record is the
// one of this battle, which in the Xtreme mode is not the one he was chosen by.
std::uint32_t own_line_said(Cpu &c) {
    constexpr std::uint32_t kInBattle = 0x198;
    for (std::uint32_t player = 0; player < 2; ++player)
        if (speaks_as_officer(player) && ld16(player_at(player) + kInBattle) == c.r[18].w[0]) set(c.r[1], 1);
    return 0;
}
std::uint32_t cry(Cpu &c) {  // 0x19A7D0: a0 the bank of the player, a1 the note
    const std::uint32_t player = c.r[4].w[0] == ld32(kOwnBanks) ? 0 : 1;
    if (!officer(ld8(player_at(player) + kPlayerNumber))) return 0;
    const std::uint32_t voice = ld8(record_at(ld16(player_at(player) + kPlayerRecord)) + 3);
    if (voice < kFirstVoice || voice >= kVoices || cries_loaded(voice)) return 0;
    set(c.r[8], c.r[5].w[0]);
    set(c.r[4], kBankOfAll), set(c.r[5], voice), set(c.r[6], 0x7F), set(c.r[7], 0x40);  // as loud as the player's own, in the middle
    return ENTER(0x1998C0);
}

// Before a duel the one who is challenged says that he accepts. The script has seven lines for every voice, and that one (the fourth) is empty for the
// officers, because they are never the ones who are asked. The disc has it, though: the recordings (406, 414 ...) and the movements of the lips. What
// they say was found by listening with a speech recognizer, and nothing is written for the voice it did not understand.
constexpr std::uint32_t kLinesEach = 7, kAccepts = 3;
std::uint32_t duel_line(Cpu &c) {  // 0x20D250: a0 the block of lines, a1 the number of the line
    static constexpr const char *kLines[] = {"I accept!@0406", "@0414", "I accept your challenge!@0422", "Are you quite finished?@0430", "Hah! All right!@0438", "Enough talk! Let's go!@0446"};
    static const bool log = std::getenv("DW4_DW5_LOG") != nullptr;
    if (log && c.r[4].w[0] == 1) std::fprintf(stderr, "[dw5] duel: line %u of voice %u\n", c.r[5].w[0] % kLinesEach, c.r[5].w[0] / kLinesEach);
    if (c.r[4].w[0] == 1 && c.r[5].w[0] % kLinesEach == kAccepts && dw5::speaks(c.r[5].w[0] / kLinesEach)) {
        set(c.r[2], dw5::duel_line(c.r[5].w[0] / kLinesEach));
        return c.r[31].w[0] | kReturn;
    }
    const std::uint32_t voice = c.r[5].w[0] / kLinesEach - kFirstVoice;
    if (c.r[4].w[0] != 1 || c.r[5].w[0] % kLinesEach != kAccepts || voice >= std::size(kLines)) return 0;
    const char *line = kLines[voice];
    for (std::uint32_t i = 0; i <= std::strlen(line); ++i) st8(kLine + i, static_cast<std::uint8_t>(line[i]));
    set(c.r[2], kLine);
    return c.r[31].w[0] | kReturn;
}

// ---------------------------------------------------------------- saving

std::uint32_t begins_new(Cpu &) {  // 0x13C710: everybody gets what he begins with
    if (ld32(kRecords)) fresh();
    else st32(kMark, 0);
    return 0;
}
std::uint32_t from_card(Cpu &c) {  // 0x13AB30 data from the card is taken, from a0
    st32(kMark, 0);  // the next one who asks reads the file
    edited::taken_xl(c.r[4].w[0]);
    guards::forget();
    return 0;
}
std::uint32_t from_last(Cpu &) {  // 0x13AA90 back to what was saved last
    st32(kMark, 0);
    edited::taken_xl(0x45B9E0);
    guards::forget();
    return 0;
}
std::uint32_t to_card(Cpu &c) {  // 0x13ABB0
    edited::written_xl(c);
    guards::written();
    save();
    xtreme::to_card();
    return 0;
}

}  // namespace dw4ce::officers
