// The officers on the versus screen and in the rankings.
//
// Both write names in a narrow lettering of which the game only has the 42 names of its characters, as pictures. mods/build_names.py sets the other 244
// in it (games/dw4ce/names.bin); here they are put in their places.
//
// The rankings are five tables of ten places: the number of the character, a byte each (0x464A98), and what he has achieved. An officer is there as 47
// or 48, and which one it was is in our own memory and in the file beside the memory card. The pages that show them have the names and the eyes of the
// 42 as two sheets of pictures. In these the officers get the room of characters who are in none of the rankings, and the pages are told their numbers.

#include "dw4ce.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

namespace dw4ce::officers {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kCharacters = 42, kRankings = 0x464A98;
constexpr std::uint32_t kShiftRead = 0x62D38C, kShiftWrite = 0x62D3E0;  // where everybody below a new entry moves down by one (results overlay)
constexpr std::uint32_t kLarge = 160 * 64 / 2, kSmall = 92 * 32 / 2;    // bytes of a picture of a name, two pixels each

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }

// The pictures of a name: the large one, and behind it the small one. Null without the file
const std::uint8_t *name_pictures(std::uint32_t name) {
    static const std::vector<std::uint8_t> file = [] {
        std::vector<std::uint8_t> data;
        const std::string path = g_options.game_dir + "/names.bin";
        std::FILE *f = os::open(path, "rb");
        if (!f) return std::fprintf(stderr, "[officers] no %s\n", path.c_str()), data;
        std::fseek(f, 0, SEEK_END);
        data.resize(static_cast<std::size_t>(std::ftell(f)));
        std::fseek(f, 0, SEEK_SET);
        const bool good = std::fread(data.data(), 1, data.size(), f) == data.size();
        std::fclose(f);
        std::uint32_t head[4]{};
        if (good && data.size() >= sizeof head) std::memcpy(head, data.data(), sizeof head);
        if (head[0] != 0x4E344544 || head[1] != 1 || head[2] != kCharacters || data.size() != sizeof head + head[3] * (kLarge + kSmall)) data.clear();  // build_names.py's
        return data;
    }();
    const std::size_t at = 16 + (static_cast<std::size_t>(name) - kCharacters) * (kLarge + kSmall);
    return name < kCharacters || at + kLarge + kSmall > file.size() ? nullptr : file.data() + at;
}

// Whose room each officer of the rankings gets: pairs of a record and a character's number
std::vector<std::pair<std::uint32_t, std::uint32_t>> rooms() {
    std::array<bool, kCharacters> taken{};
    for (std::uint32_t i = 0; i < kRankPlaces; ++i)
        if (const std::uint32_t who = ld8(kRankings + i); who < kCharacters) taken[who] = true;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
    std::uint32_t next = 0;
    for (std::uint32_t i = 0; i < kRankPlaces; ++i) {
        if (!officer(ld8(kRankings + i))) continue;
        const std::uint32_t record = rank_record(i);
        if (name_of(record) < kCharacters) continue;  // the file beside the card is gone, and with it who this was
        if (std::any_of(out.begin(), out.end(), [&](const auto &o) { return o.first == record; })) continue;
        while (next < kCharacters && taken[next]) ++next;
        if (next == kCharacters) break;
        out.emplace_back(record, next++);
    }
    return out;
}

}  // namespace

void draw_versus_name(std::uint32_t number, std::uint32_t pixels) {
    if (const std::uint8_t *from = name_pictures(name_of(record_of_player(number))))
        for (std::uint32_t i = 0; i < kLarge; ++i) st8(pixels + i, from[i]);
}

std::uint32_t rank_entered(Cpu &c) {  // 0x2212E0: a0 the table, a1 the place, a2 who
    const std::uint32_t place = c.r[4].w[0] * 10 + c.r[5].w[0], who = c.r[6].w[0] & 0xFF;
    if (place >= kRankPlaces || !officer(who)) return 0;
    set_rank_record(place, c.r[31].w[0] == kShiftWrite && place % 10 ? rank_record(place - 1) : record_of_player(who));
    return 0;
}

std::uint32_t rank_asked(Cpu &c) {  // 0x2213B0: a0 the table, a1 the place, who in v0
    const std::uint32_t place = c.r[4].w[0] * 10 + c.r[5].w[0];
    if (place >= kRankPlaces || !officer(ld8(kRankings + place)) || c.r[31].w[0] == kShiftRead) return 0;
    std::uint32_t room = kCharacters - 1;
    for (const auto &[record, number] : rooms())
        if (record == rank_record(place)) room = number;
    set(c.r[2], room);
    return c.r[31].w[0] | kReturn;
}

// A picture of these pages has been loaded, to v0. The two sheets are known by their size
std::uint32_t rankings_sheet(Cpu &c) {  // 0x632D04 in the select overlay, 0x62CFF0 in that of the results
    const std::uint32_t file = c.r[2].w[0];
    if (file < 0x100000 || file > 0x1F00000 || file & 3 || ld32(file) != 0x324D4954) return 0;
    const std::uint32_t wide = ld16(file + 0x24), high = ld16(file + 0x26), pixels = file + 0x40;
    if (wide == 184 && high == 672)  // two columns of 92 x 32, two pixels a byte
        for (const auto &[record, number] : rooms())
            if (const std::uint8_t *from = name_pictures(name_of(record)))
                for (std::uint32_t i = 0; i < kSmall; ++i) st8(pixels + (number % 21 * 32 + i / 46) * 92 + number / 21 * 46 + i % 46, from[kLarge + i]);
    if (wide == 128 && high == 1008)  // one of 128 x 24
        for (const auto &[record, number] : rooms()) draw_eyes(portrait_of(record), pixels + number * 24 * 128, pixels + 128 * 1008);
    return 0;
}

// The results of a challenge: above 42 everybody is the shadow edited officers are shown as. The number goes to the painting and into the rankings
std::uint32_t challenge_results(Cpu &c) {  // 0x62CAF4, results overlay: the number is in v0
    if (ld32(0x62CAF0) == 0x2841002Bu && officer(c.r[2].w[0])) set(c.r[1], 1);
    return 0;
}

// The versus screen has the 42 only: the slti before has said no
std::uint32_t versus_painting(Cpu &c) {  // 0x635100, select overlay: the number is in v0
    if (ld32(0x6350FC) == 0x2841002Au && officer(c.r[2].w[0])) set(c.r[1], 1);
    return 0;
}
std::uint32_t versus_name(Cpu &c) {  // 0x224880: the number is in v1
    if (officer(c.r[3].w[0])) set(c.r[1], 1);
    return 0;
}

}  // namespace dw4ce::officers
