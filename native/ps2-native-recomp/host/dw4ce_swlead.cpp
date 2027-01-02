// Officers of Samurai Warriors: Xtreme Legends who lead a squad of the player with a weapon they have been lent (dw4ce_force.cpp, dw4ce_gear.cpp).
//
// In dw4ce_swguards.cpp the weapon of everybody is a part of his body. Whoever is lent another one needs his body without it: the 19 have that as characters of a player (dw4ce_dw5.cpp), the others
// are in a file of their own, sw1_lead.bin (mods/build_sw1_lead.py). And whoever carries a weapon of the 19, of whichever game he is, has its moves: a row for each of the 19 in the table of moves,
// beside the two of the players. Where their weapons lie is in dw4ce_dw5.cpp (lead()).
#include "dw4ce_swlead.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_swguards.hpp"

#include "ps2/disc.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <bit>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce::swlead {

using namespace ps2;

namespace {

constexpr std::uint32_t kMagic = 0x4C315753, kVersion = 1, kFirstFile = 0x7F00, kMostFiles = 0x80, kSectors = 0xFDA000;
constexpr std::uint32_t kGameFiles = 0x453320, kAllRecords = 0x362678, kRecordSize = 24, kSwing = 0x362AF8, kBodyBytes = 52 + kinds::kSwingSize;
constexpr std::uint32_t kFilesAt = dw5::kLeadFiles, kReaches = kFilesAt + kMostFiles * 8;
static_assert(kReaches + 4 * dw5::kOfSw1 <= kFilesAt + dw5::kLeadFilesSize);
static_assert(kinds::kRows + (kFirstBody + kBodies) * kinds::kRowSize <= kinds::kSwing && kFirstStyle + dw5::kOfSw1 <= 200);
static_assert(kFirstRecord >= swguards::kFirstRecord + 2 * swguards::men && (kFirstRecord + kRecords) * kRecordSize <= 0x6000);  // (the table has room for 1,024)

struct File {
    std::uint32_t head[6] = {};  // magic, version, first file, files, first body, bodies
    std::vector<std::uint8_t> bodies;
    std::vector<std::uint32_t> places;
};
const File &theirs() {
    static const File file = [] {
        File f;
        std::vector<std::uint8_t> all;
        if (std::FILE *in = os::open(g_options.game_dir + "/sw1_lead.bin", "rb")) {
            std::fseek(in, 0, SEEK_END), all.resize(static_cast<std::size_t>(std::ftell(in))), std::fseek(in, 0, SEEK_SET);
            if (std::fread(all.data(), 1, all.size(), in) != all.size()) all.clear();
            std::fclose(in);
        }
        if (all.size() < sizeof f.head) return f;
        std::memcpy(f.head, all.data(), sizeof f.head);
        const auto &h = f.head;
        const std::size_t places = sizeof f.head + std::size_t{h[5]} * kBodyBytes;
        if (h[0] != kMagic || h[1] != kVersion || h[2] != kFirstFile || h[3] > kMostFiles || h[4] != kFirstBody || h[5] != kBodies || all.size() < places + h[3] * 8) {
            std::fprintf(stderr, "[leaders] sw1_lead.bin is not what this version needs\n");
            return File{};
        }
        f.bodies.assign(all.begin() + sizeof f.head, all.begin() + static_cast<std::ptrdiff_t>(places));
        f.places.resize(h[3] * 2), std::memcpy(f.places.data(), all.data() + places, h[3] * 8);
        disc::add_extra(kSectors, std::move(all));
        return f;
    }();
    return file;
}

// Whose look each of our bodies is (LOOKS of mods/build_sw1_lead.py)
constexpr std::uint32_t kNone = ~0u;
std::uint32_t look_of(std::uint32_t man) {
    constexpr std::uint8_t kOfficers[] = {4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 11, 12};
    if (man == swguards::captain_sword || man == swguards::captain_spear) return 0;
    if (man == swguards::mistress_naginata) return 1;
    if (man == swguards::master_monk) return 2;
    if (man == swguards::spy_leader) return 3;
    return man - swguards::first_officer < std::size(kOfficers) ? kOfficers[man - swguards::first_officer] : kNone;
}
void put(std::uint32_t at, const std::uint8_t *from, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) st8(at + static_cast<std::uint32_t>(i), from[i]);
}
}  // namespace

bool is(std::uint32_t body) { return body - kFirstBody < kBodies; }
bool can(std::uint32_t man) {
    if (!swguards::here()) return false;
    return man >= swguards::first_famous && man < swguards::men ? dw5::present(dw5::kOfDw5 + man - swguards::first_famous) : look_of(man) != kNone && !theirs().places.empty();
}
std::uint32_t record(std::uint32_t place, std::uint32_t like, std::uint32_t man) {
    const std::uint32_t all = ld32(kAllRecords), n = kFirstRecord + place, at = all + n * kRecordSize;
    if (place >= kRecords || !can(man)) return like;
    for (std::uint32_t i = 0; i < kRecordSize; i += 4) st32(at + i, ld32(all + like * kRecordSize + i));
    if (man >= swguards::first_famous) st8(at + 4, static_cast<std::uint8_t>(dw5::kFirstBody + man - swguards::first_famous)), st8(at + 5, 0);  // as a player has him, in his first costume
    else st8(at + 4, static_cast<std::uint8_t>(kFirstBody + look_of(man)));
    return n;
}

void records() {
    if (!swguards::here()) return;
    const File &f = theirs();
    for (std::uint32_t i = 0; i < f.head[5]; ++i) put(kinds::kRows + (kFirstBody + i) * kinds::kRowSize, f.bodies.data() + i * kBodyBytes, kinds::kRowSize);
    for (std::uint32_t i = 0; i < f.head[3]; ++i) st32(kFilesAt + i * 8, kSectors + f.places[i * 2]), st32(kFilesAt + i * 8 + 4, f.places[i * 2 + 1]);
}
// Behind swguards::battle(), which has put the game's table of what swings where there is room
void battle() {
    if (!swguards::here() || ld32(kSwing) != kinds::kSwing) return;
    const File &f = theirs();
    for (std::uint32_t i = 0; i < f.head[5]; ++i) {
        const std::uint8_t *his = f.bodies.data() + i * kBodyBytes;
        const std::uint32_t to = kinds::kSwing + (88 + kFirstBody + i) * kinds::kSwingSize;
        if (his[50]) put(to, his + 52, kinds::kSwingSize);
        else for (std::uint32_t k = 0; k < kinds::kSwingSize; k += 4) st32(to + k, ld32(kinds::kSwing + (88 + 48) * kinds::kSwingSize + k));  // as its infantry
    }
}

bool file(std::uint32_t &number) {
    const std::uint32_t n = (number & 0xFFFF) - kFirstFile;
    if (n >= kMostFiles || running() != Game::Xl || n >= theirs().places.size() / 2) return false;
    number = (kFilesAt - kGameFiles) / 8 + n;
    return true;
}

// 0x1F3214 (Empires 0x1F072C), v0 the number of somebody's kind of moves, v1 four times that: from how far the computer strikes with them (see swguards::reach_asked, whose numbers for the 19 these are).
// Empires has no such leaders, but there the computer plays the 19 themselves, and their moves, 69 to 87, are behind its table too: with the 0 there they ran into everybody without a blow.
// Samurai Warriors adds 50 to its number, how wide a man is (file 2192, +0x88), this game 20 (0x1F06EC): the 30 between them are added. The leaders in Xtreme Legends hit no more with them (one fight), theirs stay
std::uint32_t reach_asked(Cpu &c) {
    constexpr std::uint16_t kFrom[dw5::kOfSw1] = {250, 270, 170, 170, 250, 170, 170, 170, 130, 130, 130, 150, 130, 130, 190, 250, 130, 250, 130};  // Yukimura to Ina
    const std::uint32_t k = c.r[2].w[0] - (running() == Game::Empires ? dw5::kFirstMovesInEmpires : kFirstStyle);
    if (k >= dw5::kOfSw1 || running() == Game::Other) return 0;
    const bool xl = running() == Game::Xl;
    const std::uint32_t at = (xl ? kReaches : own::kReachesOfEmpires + 4 * dw5::kFirstMovesInEmpires) + 4 * k;
    st32(at, std::bit_cast<std::uint32_t>(static_cast<float>(kFrom[k] + (xl ? 0 : 30))));
    c.r[3].sd[0] = static_cast<std::int32_t>(at - (xl ? 0x31B3A0 : 0x37E7C0));
    return 0;
}

// 0x2DB2F4 and 0x2DB50C, v0 a kind of moves, at whether it is one of the 44 of the characters: what the computer may do with them in a duel, and so how an officer of a squad thinks at his best
std::uint32_t like_a_character(Cpu &c) {
    if (c.r[2].w[0] - kFirstStyle < dw5::kOfSw1 && running() == Game::Xl) c.r[1].sd[0] = 1;
    return 0;
}

}  // namespace dw4ce::swlead
