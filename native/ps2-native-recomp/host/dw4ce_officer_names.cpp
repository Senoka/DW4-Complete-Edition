// The officers on the versus screen and in the rankings.
//
// Both write names in a narrow lettering of which the game only has the 42 names of its characters, as pictures. mods/build_names.py sets the other 244
// in it (games/dw4ce/names.bin); here they are put in their places.
//
// The rankings are five tables of ten places: the number of the character, a byte each (0x464A98), and what he has achieved. An officer is there as 47
// or 48, and which one it was is in our own memory and in the file beside the memory card. The pages that show them have the names and the eyes of the
// 42 as two sheets of pictures. In these the officers get the room of characters who are in none of the rankings, and the pages are told their numbers.
//
// The officers of the editor are in neither: in the versus and the challenge mode the original does not offer them. Our list does, and until 1.8 they were Yue Ying
// there. Their names are put together from the letters the game writes them with everywhere else, in the colours of the pictures. Since they can be made
// anew or deleted, the rankings keep the name and the portrait of the moment.

#include "dw4ce.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_draw.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce::officers {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kCharacters = 42, kRankings = 0x464A98;
constexpr std::uint32_t kShiftRead = 0x62D38C, kShiftWrite = 0x62D3E0;  // where everybody below a new entry moves down by one (results overlay)
constexpr std::uint32_t kLarge = 160 * 64 / 2, kSmall = 92 * 32 / 2;    // bytes of a picture of a name, two pixels each
constexpr std::uint32_t kLetters = 0x300980, kLetterWidths = 0x300600;  // 0x138C60: from the space on, 16 x 20 with two pixels a byte, 0 to 3 each
constexpr std::uint32_t kPlayersNumber = 0x46E66A;                      // 0x147680: who the first player is
constexpr int kLetterWide = 16, kLetterHigh = 20, kLetterFoot = 16;     // the rows above the line they stand on

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }

// The pictures of a name: the large one, and behind it the small one. Null without the file
const std::uint8_t *name_pictures(std::uint32_t name) {
    if (const std::uint8_t *own = dw5::narrow_name(name)) return own;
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

// A name of the editor. `to` gets the number of a colour for each pixel; of the 16 at `palette` the first are the black of the outline, more and more of it,
// the others the letters. The letters stand on rows `top` to `foot` as those of the 42 do
struct Form { int wide, high, top, foot, left; float across, thin, gain; };  // left: where they begin, -1 in the middle
constexpr Form kLargeForm{160, 64, 17, 46, -1, 1.35f, 0.2f, 1.6f}, kSmallForm{92, 32, 3, 20, 3, 0.85f, 0.05f, 2.1f};
std::vector<std::uint8_t> written(const std::string &name, const Form &f, std::uint32_t palette) {
    int length = 0;
    for (const char c : name) length += static_cast<int>(ld32(kLetterWidths + (static_cast<std::uint8_t>(c) - 32u) * 4));
    const int row = length + kLetterWide;
    std::vector<float> line(static_cast<std::size_t>(row * kLetterHigh));
    int at = 0;
    for (const char c : name) {
        const std::uint32_t letter = static_cast<std::uint8_t>(c) - 32u;
        for (int y = 0; y < kLetterHigh; ++y)
            for (int x = 0; x < kLetterWide; ++x) {
                const std::uint32_t two = ld8(kLetters + letter * 160 + static_cast<std::uint32_t>(y * kLetterWide + x) / 2);
                float &ink = line[static_cast<std::size_t>(y * row + at + x)];
                ink = std::max(ink, static_cast<float>(std::min<std::uint32_t>(x & 1 ? two >> 4 : two & 15, 3)) / 3.0f);
            }
        at += static_cast<int>(ld32(kLetterWidths + letter * 4));
    }
    const int room = f.wide - (f.left < 0 ? 10 : f.left + 2);
    const float across = std::min(f.across, static_cast<float>(room) / static_cast<float>(std::max(length, 1))), down = static_cast<float>(f.foot - f.top + 1) / kLetterFoot;
    const float left = f.left < 0 ? (static_cast<float>(f.wide) - static_cast<float>(length) * across) / 2 : static_cast<float>(f.left);
    const auto source = [&](int x, int y) { return x < 0 || y < 0 || x >= row || y >= kLetterHigh ? 0.0f : line[static_cast<std::size_t>(y * row + x)]; };
    std::vector<float> ink(static_cast<std::size_t>(f.wide * f.high));
    for (int y = 0; y < f.high; ++y)
        for (int x = 0; x < f.wide; ++x) {
            const float u = (static_cast<float>(x) + 0.5f - left) / across - 0.5f, v = (static_cast<float>(y - f.top) + 0.5f) / down - 0.5f;
            const int a = static_cast<int>(std::floor(u)), b = static_cast<int>(std::floor(v));
            const float s = u - static_cast<float>(a), t = v - static_cast<float>(b);
            const float value = (source(a, b) * (1 - s) + source(a + 1, b) * s) * (1 - t) + (source(a, b + 1) * (1 - s) + source(a + 1, b + 1) * s) * t;
            ink[static_cast<std::size_t>(y * f.wide + x)] = std::clamp((value - f.thin) * f.gain, 0.0f, 1.0f);
        }
    std::vector<std::uint8_t> out(ink.size());
    const auto full = static_cast<float>(ld8(palette + 15 * 4));
    for (int y = 0; y < f.high; ++y)
        for (int x = 0; x < f.wide; ++x) {
            const auto i = static_cast<std::size_t>(y * f.wide + x);
            const float light = ink[i] * full;
            float near = 0;
            for (int q = -3; q <= 3; ++q)
                for (int p = -3; p <= 3; ++p)
                    if (x + p >= 0 && x + p < f.wide && y + q >= 0 && y + q < f.high)
                        near = std::max(near, ink[static_cast<std::size_t>((y + q) * f.wide + x + p)] * std::clamp(1.35f - std::sqrt(static_cast<float>(p * p + q * q)) * 0.38f, 0.0f, 1.0f));
            const bool letter = light >= 20;
            float least = 1e9f;
            for (std::uint32_t k = 0; k < 16; ++k) {
                const auto bright = static_cast<float>(ld8(palette + k * 4)), alpha = static_cast<float>(ld8(palette + k * 4 + 3));
                if (letter ? alpha < 128 : bright > 19) continue;
                if (const float off = letter ? std::fabs(bright - light) : std::fabs(alpha - near * 128); off < least) least = off, out[i] = static_cast<std::uint8_t>(k);
            }
        }
    return out;
}
std::uint32_t two_of(const std::vector<std::uint8_t> &picture, std::uint32_t i) { return static_cast<std::uint32_t>(picture[i * 2] | picture[i * 2 + 1] << 4); }

// Who is at this place of the rankings: an officer's record, or from kMadeHere on somebody of the editor, by the first place that has him
std::uint32_t who_at(std::uint32_t place) {
    const std::uint32_t record = rank_record(place);
    if (record != kMadeHere) return record;
    const RankMade him = rank_made(place);
    for (std::uint32_t i = 0; i < place; ++i)
        if (rank_record(i) == kMadeHere && made(ld8(kRankings + i)) && rank_made(i) == him) return kMadeHere + i;
    return kMadeHere + place;
}

// Whose room each officer of the rankings gets: pairs of a record and a character's number
std::vector<std::pair<std::uint32_t, std::uint32_t>> rooms() {
    std::array<bool, kCharacters> taken{};
    for (std::uint32_t i = 0; i < kRankPlaces; ++i)
        if (const std::uint32_t who = ld8(kRankings + i); who < kCharacters) taken[who] = true;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
    std::uint32_t next = 0;
    for (std::uint32_t i = 0; i < kRankPlaces; ++i) {
        if (const std::uint32_t who = ld8(kRankings + i); !officer(who) && !made(who)) continue;
        const std::uint32_t record = who_at(i);
        if (record < kMadeHere ? name_of(record) < kCharacters : rank_made(i).name.empty()) continue;  // the file beside the card is gone, and with it who this was
        if (std::any_of(out.begin(), out.end(), [&](const auto &o) { return o.first == record; })) continue;
        while (next < kCharacters && taken[next]) ++next;
        if (next == kCharacters) break;
        out.emplace_back(record, next++);
    }
    return out;
}

}  // namespace

void draw_versus_name(std::uint32_t number, std::uint32_t pixels) {
    if (made(number)) {
        const std::vector<std::uint8_t> name = written(edited::name_in(number - kCharacters), kLargeForm, pixels + kLarge);
        for (std::uint32_t i = 0; i < kLarge; ++i) st8(pixels + i, two_of(name, i));
        return;
    }
    if (const std::uint8_t *from = name_pictures(name_of(record_of_player(number))))
        for (std::uint32_t i = 0; i < kLarge; ++i) st8(pixels + i, from[i]);
}

std::uint32_t rank_entered(Cpu &c) {  // 0x2212E0: a0 the table, a1 the place, a2 who
    const std::uint32_t place = c.r[4].w[0] * 10 + c.r[5].w[0], who = c.r[6].w[0] & 0xFF;
    if (place >= kRankPlaces || !(officer(who) || made(who))) return 0;
    if (c.r[31].w[0] == kShiftWrite && place % 10) return set_rank_record(place, rank_record(place - 1)), set_rank_made(place, rank_made(place - 1)), 0;
    if (officer(who)) return set_rank_record(place, record_of_player(who)), 0;
    const std::uint32_t him = ld8(kPlayersNumber);  // the page has made 42 of all four
    if (!made(him)) return set_rank_record(place, 0), 0;
    set_rank_record(place, kMadeHere), set_rank_made(place, {edited::name_in(him - kCharacters), looks::face_of_number(him)});
    return 0;
}

std::uint32_t rank_asked(Cpu &c) {  // 0x2213B0: a0 the table, a1 the place, who in v0
    const std::uint32_t place = c.r[4].w[0] * 10 + c.r[5].w[0];
    if (const std::uint32_t who = place < kRankPlaces ? ld8(kRankings + place) : 0; !(officer(who) || made(who)) || c.r[31].w[0] == kShiftRead) return 0;
    std::uint32_t room = kCharacters - 1;
    for (const auto &[record, number] : rooms())
        if (record == who_at(place)) room = number;
    set(c.r[2], room);
    return c.r[31].w[0] | kReturn;
}

// A picture of these pages has been loaded, to v0. The two sheets are known by their size
std::uint32_t rankings_sheet(Cpu &c) {  // 0x632D04 in the select overlay, 0x62CFF0 in that of the results
    const std::uint32_t file = c.r[2].w[0];
    dw5::test_rankings();
    if (file < 0x100000 || file > 0x1F00000 || file & 3 || ld32(file) != 0x324D4954) return 0;
    const std::uint32_t wide = ld16(file + 0x24), high = ld16(file + 0x26), pixels = file + 0x40;
    if (wide == 184 && high == 672) {  // two columns of 92 x 32, two pixels a byte
        for (const auto &[record, number] : rooms())
            if (record >= kMadeHere) {
                const std::vector<std::uint8_t> name = written(rank_made(record - kMadeHere).name, kSmallForm, pixels + 184 * 672 / 2);
                for (std::uint32_t i = 0; i < kSmall; ++i) st8(pixels + (number % 21 * 32 + i / 46) * 92 + number / 21 * 46 + i % 46, two_of(name, i));
            } else if (const std::uint8_t *from = name_pictures(name_of(record)))
                for (std::uint32_t i = 0; i < kSmall; ++i) st8(pixels + (number % 21 * 32 + i / 46) * 92 + number / 21 * 46 + i % 46, from[kLarge + i]);
    }
    if (wide == 128 && high == 1008)  // one of 128 x 24
        for (const auto &[record, number] : rooms()) draw_eyes(record >= kMadeHere ? rank_made(record - kMadeHere).face : portrait_of(record), pixels + number * 24 * 128, pixels + 128 * 1008);
    return 0;
}

// The results of a challenge: above 42 everybody is the shadow edited officers are shown as. The number goes to the painting and into the rankings
std::uint32_t challenge_results(Cpu &c) {  // 0x62CAF4, results overlay: the number is in v0
    if (ld32(0x62CAF0) == 0x2841002Bu && officer(c.r[2].w[0])) set(c.r[1], 1);
    return 0;
}

// The versus screen has the 42 only: the slti before has said no
std::uint32_t versus_painting(Cpu &c) {  // 0x635100, select overlay: the number is in v0
    if (ld32(0x6350FC) == 0x2841002Au && (officer(c.r[2].w[0]) || made(c.r[2].w[0]))) set(c.r[1], 1);
    return 0;
}
std::uint32_t versus_name(Cpu &c) {  // 0x224880: the number is in v1
    if (officer(c.r[3].w[0]) || made(c.r[3].w[0])) set(c.r[1], 1);
    return 0;
}

// LOAD FILE of Musou Mode: eight stories, each with the name of who plays it. The game has four pictures of names for the officers of the editor, by the place they
// stand in, and who stood there may be back on the shelf; the game's own officers were the fourth of them. Their names are written over it then. s2 is the packet of a story, s7 which one. How far to the
// right its panel is stands on the stack only, with 0x184 added: s5 has the height of its picture by then. (Up to 1.28.1 s5 was taken for it: each row further down had its name 112 further to the right, beside
// the panel from the third on.)
namespace {
constexpr std::uint32_t kPanelRight = 0x190, kPanelMore = 0x184, kNameHigh = 0x140, kNameAt = 0x134;  // on the stack of 0x21B7E0; and where the game's own name begins in the panel
constexpr std::uint32_t kStoryName = 0x13F0, kStoryPackets = 0x7E0C000, kStoryPacket = 0x800, kNamePointers = 0x3345B0;
std::string g_story;

// A name in black as 0x138C60 paints it, letter beside letter (one more between them where a letter is narrower than 16) in a picture of 128 x 20, and as wide as the page shows that picture. A name that
// is longer gets narrower letters, as Sun Shang Xiang has them
void name_drawn(draw::Packet &p, const std::string &s, int x, int y, int wide, int z) {
    const auto step = [](char c) { const std::uint32_t n = static_cast<std::uint8_t>(c) - 0x20u, w = n > 95 ? 0 : ld32(draw::kFontWidths + n * 4); return n > 95 ? 0 : w + (w < 16); };
    const std::uint64_t font = ld64(draw::kFontTex0);
    std::uint32_t along = 0, length = 0;
    for (const char c : s) length += step(c);
    const std::uint32_t w = static_cast<std::uint32_t>(wide) * 128 / std::max(length, 128u);
    for (const char c : s) {
        const std::uint32_t n = static_cast<std::uint8_t>(c) - 0x20u;
        if (n > 95) continue;
        if (n) {
            draw::sprite(p, font, {static_cast<int>(n % 16 * 16), static_cast<int>(n / 16 * 20), 16, 20}, {x, y, 16, 20}, 128, z, true, 0);
            st16(p.at - 24, static_cast<std::uint16_t>(draw::screen_x(x) + along * w / 8));  // its two corners, in sixteenths
            st16(p.at - 8, static_cast<std::uint16_t>(draw::screen_x(x) + (along + 16) * w / 8));
        }
        along += step(c);
    }
}

std::string name_text(std::uint32_t record) {
    std::string s;
    for (std::uint32_t at = dw5::is(record) ? dw5::name_text(name_of(record)) : ld32(kNamePointers + name_of(record) * 4); at && ld8(at) && s.size() < 32; ++at) s += static_cast<char>(ld8(at));
    return s;
}
}  // namespace
std::uint32_t story_shown(Cpu &c) {  // 0x21C594: the packet is ready
    const std::uint32_t story = c.r[23].w[0], file = edited::in_story(story), record = edited::officer_in_story(story, 0);
    if (file) g_story = edited::name_on_shelf(file & 0x7F);
    else if (record != edited::kNobody) g_story = name_text(record);
    if (!g_story.empty()) st64(c.r[18].w[0] + kStoryName + 0x68, 0x3F80000000000000ull);  // the colour of the name, which is black: nothing of it
    return 0;
}
std::uint32_t story_named(Cpu &c) {  // 0x21C5A0: and in the list
    if (g_story.empty()) return 0;
    draw::Packet p(kStoryPackets + (ld32(draw::kBuffer) & 1) * 0x4000 + (c.r[23].w[0] & 7) * kStoryPacket);
    name_drawn(p, g_story, static_cast<int>(ld32(c.r[29].w[0] + kPanelRight) - kPanelMore + kNameAt), static_cast<int>(ld32(c.r[29].w[0] + kNameHigh)), 128, 10);
    const std::uint32_t start = p.start;
    draw::link(start, p.close());
    g_story.clear();
    return 0;
}

// The ranking of the Xtreme mode: ten numbers at 0x465EAC, on two pages with the small portrait and the name. Who it was is kept behind those of the challenges
namespace {
constexpr std::uint32_t kXtremeRanks = 0x465EAC, kWritesName = 0x0C04E2C8;  // a call of 0x138B20
struct Written { std::string name; int x, y, z, wide; };
std::vector<Written> g_written;
bool ours_ranked(std::uint32_t place) {
    const std::uint32_t who = place < kXtremePlaces ? ld8(kXtremeRanks + place) : 0, record = place < kXtremePlaces ? rank_record(kRankPlaces + place) : 0;
    return (officer(who) && record && record < kMadeHere) || (made(who) && record == kMadeHere && !rank_made(kRankPlaces + place).name.empty());
}
}  // namespace
std::uint32_t xtreme_rank_face(std::uint32_t place) {
    if (!ours_ranked(place)) return 0;
    const std::uint32_t record = rank_record(kRankPlaces + place);
    return record == kMadeHere ? rank_made(kRankPlaces + place).face : portrait_of(record);
}
std::uint32_t xtreme_ranked(Cpu &c) {  // 0x2DD958: somebody new is at place s5, and all below him have moved down by one
    const std::uint32_t place = c.r[21].w[0], who = xtreme_number();
    if (place >= kXtremePlaces) return 0;
    for (std::uint32_t i = kXtremePlaces - 1; i > place; --i) set_rank_record(kRankPlaces + i, rank_record(kRankPlaces + i - 1)), set_rank_made(kRankPlaces + i, rank_made(kRankPlaces + i - 1));
    set_rank_record(kRankPlaces + place, made(who) ? kMadeHere : xtreme_record());
    set_rank_made(kRankPlaces + place, made(who) ? RankMade{edited::name_in(who - kCharacters), looks::face_of_number(who)} : RankMade{});
    return 0;
}
std::uint32_t name_written(Cpu &c) {  // 0x138B20: a name is put into a packet, a2 and a3 where, t0 how far in front, t1 how wide; s3 the place on both pages
    if (const std::uint32_t to = dw5::name_drawn(c, 0x138B20)) return to;
    const std::uint32_t from = c.r[31].w[0], place = c.r[19].w[0];
    if ((from != 0x61FD58 && from != 0x62C734) || ld32(from - 8) != kWritesName || !ours_ranked(place)) return 0;
    const std::uint32_t record = rank_record(kRankPlaces + place);
    g_written.push_back({record == kMadeHere ? rank_made(kRankPlaces + place).name : name_text(record), static_cast<int>(c.r[6].w[0]), static_cast<int>(c.r[7].w[0]), static_cast<int>(c.r[8].w[0]), static_cast<int>(c.r[9].w[0])});
    set(c.r[6], 1000);  // the game's own goes beside the screen
    return 0;
}
std::uint32_t names_written(Cpu &) {  // 0x620050, 0x62CA34: all the rows are in the list
    if (g_written.empty()) return 0;
    draw::Packet p(kStoryPackets + (ld32(draw::kBuffer) & 1) * 0x4000);
    for (const Written &w : g_written) name_drawn(p, w.name, w.x, w.y, w.wide, w.z);
    const std::uint32_t start = p.start;
    draw::link(start, p.close());
    g_written.clear();
    return 0;
}

}  // namespace dw4ce::officers
