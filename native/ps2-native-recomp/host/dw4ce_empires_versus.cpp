// The 19 of Samurai Warriors on the select page of Empires' VS MODE (the overlay that begins at 0x6A5000).
//
// The page is a field of 47 places: 42 characters, the question mark, and the four created officers, where there are some. A place is a number (0 to 46), a table at 0x6AFE00 says whose it is, and
// everything else goes by who that is: 0 to 41 a character, 42 to 45 a created officer. The 19 stand around that field, in the same size: seven above it, two in the corners of its first row, five at
// each side. Who they are is the number of their record (281 to 299), and the page takes everybody from 42 on for a created officer, so most of it works as it is: the name, the bars. What is done here is the places themselves, the way of the cursor, and the painting.
//
// A place of ours is such a number that the game's table, read at it, is our own list: (list - 0x6AFE00) / 4 and the 18 behind it. So whatever asks the table gets the right answer.

#include "dw4ce_empires_samurai.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/memory.hpp"

#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

namespace dw4ce::samurai {

using namespace ps2;

namespace {

constexpr std::uint32_t kPage = 0x3C8BE4, kTable = 0x6AFE00, kOriginal = 47, kQuestion = 2, kFirstCreated = 42, kCreatedThere = 0xD8D8, kChosen = 0xD8B0, kCursor = 0xD8B8;
constexpr std::uint32_t kCell = 0x260, kCells = 0xBA0 + 0x4C0;                                 // what is drawn of a place, for two pictures, and where that of the first lies behind the page's address
constexpr std::uint32_t kPaintings = 0xD3B0, kPaintingSize = 0x140, kFileSize = 0xC800;        // the paintings of the created officers
constexpr std::uint32_t kFiles = dw5::kOfEmpires + 0x20000, kList = kFiles + 2 * kFileSize, kOurPaintings = kList + 0x80;  // ours: the file of each player's painting, the list, descriptions of the paintings
constexpr std::uint32_t kDrawn = dw5::kOfEmpires + 0x10000;                                    // what is drawn of our places, where a battle has the pictures of their weapons (dw4ce_dw5.cpp)
constexpr std::uint32_t kFirst = (kList - kTable) / 4;
static_assert(dw5::kOfSw1 * kCell <= 0x4000 && kOurPaintings + 4 * kPaintingSize <= dw5::kOfEmpires + dw5::kOfEmpiresSize);

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
bool here_now() { return dw5::on() && ld32(0x6A9D70) == 0x03E00008 && ld32(0x6A9D74) == 0x8F828E74; }  // (other pages are loaded to the same addresses)
bool ours(std::uint32_t place) { return place - kFirst < dw5::kOfSw1; }

struct Place { std::int32_t x, y; };
constexpr std::int32_t kLeft = 0xC2, kTop = 0x50, kWide = 0x24, kHigh = 0x2D;
Place where(std::uint32_t place) {
    if (const std::uint32_t k = place - kFirst; k < dw5::kOfSw1) {
        if (k < 7) return {kLeft + static_cast<std::int32_t>(k) * kWide, kTop - kHigh};
        if (k < 9) return {kLeft + (k == 7 ? 0 : 6 * kWide), kTop};
        return {k < 14 ? kLeft - kWide : kLeft + 7 * kWide, kTop - 23 + static_cast<std::int32_t>((k - 9) % 5) * kHigh};
    }
    const std::int32_t n = static_cast<std::int32_t>(place);
    return n < 5 ? Place{kLeft + (n + 1) * kWide, kTop} : Place{kLeft + (n - 5) % 7 * kWide, kTop + ((n - 5) / 7 + 1) * kHigh};
}
bool there(std::uint32_t place) {
    const std::uint32_t who = ld32(kTable + place * 4) - kFirstCreated;
    return who >= 4 || ld32(ld32(kPage) + kCreatedThere + who * 4);
}

// The painting of player 0 or 1: its description lies a whole number of descriptions behind those of the page, which asks for it by that number
std::uint32_t described(std::uint32_t player) {
    const std::uint32_t from = kOurPaintings + player * 2 * kPaintingSize, page = ld32(kPage) + kPaintings;
    return from + (page % kPaintingSize + kPaintingSize - from % kPaintingSize) % kPaintingSize;
}
void paint(Guest &g, std::uint32_t player, std::uint32_t k) {
    const std::uint32_t file = kFiles + player * kFileSize;
    talker_picture(k, file);
    g.arg(0, described(player)), g.arg(1, file), g.arg(2, 0x2300), g.arg(3, 0x3D40), g.call(0x1335D0);
}

}  // namespace

// 0x6A8240: the page begins
std::uint32_t versus_begins(Cpu &) {
    if (!here_now()) return 0;
    for (std::uint32_t k = 0; k < dw5::kOfSw1; ++k) st32(kList + k * 4, dw5::kEmpiresRecord + k);
    for (std::uint32_t player = 0; player < 2; ++player)  // who was chosen the last time
        if (const std::uint32_t k = ld32(ld32(kPage) + kChosen + player * 4) - dw5::kEmpiresRecord; k < dw5::kOfSw1) st32(ld32(kPage) + kCursor + player * 4, kFirst + k);
    return 0;
}
// 0x6A68F0: the frames of the created officers' paintings are made when there are any (s1 + 0x528); s6 is how one of those pictures lies in the memory of the graphics chip, s4 and s3 its size, all of them alike
std::uint32_t versus_frames(Cpu &c) {
    if (!here_now()) return 0;
    Guest g(c);
    paint(g, 0, 0), paint(g, 1, 0);
    g.arg(0, described(0)), g.arg(1, 0), g.call(0x133410);
    c.r[22].d[0] = g.w.r[2].d[0];
    g.arg(0, kFiles), set(c.r[20], g.call(0x133F00));
    g.arg(0, kFiles), set(c.r[19], g.call(0x133EF0));
    st32(c.r[17].w[0] + 0x528, 1);
    return 0;
}
// 0x6A61A4: one place has been drawn, s5 is the next one and v1 whether there is one; the 19 follow the 47
std::uint32_t versus_next(Cpu &c) {
    const std::uint32_t next = c.r[21].w[0], first = c.r[18].w[0] + 0x4C0, packet = c.r[29].w[0] + 0xC0;
    if (!here_now() || (next != kOriginal && next - kFirst > dw5::kOfSw1)) return 0;
    if (next == kOriginal) {
        for (std::uint32_t i = 0; i < dw5::kOfSw1 * kCell; i += 4) st32(kDrawn + i, ld32(first + 5 * kCell + i % kCell));  // as the first of the 42; place, portrait and light are set for each
        set(c.r[21], kFirst), st32(packet, kDrawn - 0x4C0);
    }
    set(c.r[3], next != kFirst + dw5::kOfSw1);
    return 0;
}
// 0x6A60A8: where a place (s5) is, a1 and a2, while it comes in from the side (s7)
std::uint32_t versus_place(Cpu &c) {
    if (!ours(c.r[21].w[0]) || !here_now()) return 0;
    const Place at = where(c.r[21].w[0]);
    return set(c.r[5], c.r[23].w[0] + static_cast<std::uint32_t>(at.x)), set(c.r[6], static_cast<std::uint32_t>(at.y)), 0;
}
// 0x6A62AC: where the mark of a player is, s3 and s5
std::uint32_t versus_mark(Cpu &c) {
    const std::uint32_t place = ld32(c.r[17].w[0] + 0x7478);
    if (!ours(place) || !here_now()) return 0;
    const Place at = where(place);
    return set(c.r[19], static_cast<std::uint32_t>(at.x)), set(c.r[21], static_cast<std::uint32_t>(at.y)), 0;
}
// 0x6A9AF0: the cursor at a0 goes on, a1 where the other player's is, a2 which way (0 left, 1 right, 2 up, 3 down): to what is next there, else to the far end
std::uint32_t versus_moves(Cpu &c) {
    if (!here_now()) return 0;
    const std::uint32_t at = c.r[4].w[0], other = c.r[5].w[0], way = c.r[6].w[0];
    std::uint32_t now = ld32(at);
    const auto next = [&] {
        const Place from = where(now);
        const bool across = way < 2, forward = way & 1;
        std::uint32_t best = now;
        std::int64_t best_score = INT64_MAX;
        for (std::uint32_t i = 0; i < kOriginal + dw5::kOfSw1; ++i) {
            const std::uint32_t place = i < kOriginal ? i : kFirst + i - kOriginal;
            if (place == now || !there(place)) continue;
            const Place p = where(place);
            const std::int32_t aside = std::abs(across ? p.y - from.y : p.x - from.x), on = (across ? p.x - from.x : p.y - from.y) * (forward ? 1 : -1);
            if (aside > (across ? 25 : 18) || !on) continue;
            const std::int64_t score = (on > 0 ? on : 100000 + on) * 100 + aside;  // (behind him: the farthest first)
            if (score < best_score) best_score = score, best = place;
        }
        return best;
    };
    for (std::uint32_t i = 0; i < 3; ++i)
        if (now = next(); now != other || now == kQuestion) break;
    st32(at, now);
    return c.r[31].w[0] | 1u;
}
// 0x6A6D30: a0 is the one whose painting player a1 sees now (only a created officer has one of this kind)
std::uint32_t versus_painting(Cpu &c) {
    const std::uint32_t k = c.r[4].w[0] - dw5::kEmpiresRecord, player = c.r[5].w[0] & 1, page = ld32(kPage), at = page + 0x520 + player * 4;
    if (k >= dw5::kOfSw1 || !here_now()) return 0;
    {
        Guest g(c);
        paint(g, player, k);
    }
    if (ld32(at + 0x500)) st32(at + 0x518, ld32(at + 0x518) ^ 1);
    st32(at + 0x500, 1), st32(at + 0x508, 9);
    const std::uint32_t before = ld32(at + 0x510), number = (described(player) - page - kPaintings) / kPaintingSize;
    st32(at + 0x520, before == number ? 4 : before), st32(at + 0x510, number);
    return c.r[31].w[0] | 1u;
}

// Which costume: the number at 0xD8C0, 0 to 5, which the 42 change with L1 and R1. The 19 have two, 0 and 2. 0x6A9250, 0x6A92C4, 0x6A5738: at whether v1 (v0) is one of those who may choose; 0x6A9274,
// 0x6A92E8: v1 the number, which goes on by 5 or by 1, of six; s2 the cursor. 0x6A5728: the six little figures beside the name, s1 the next one and v0 which is lit, s4 + 0x3888 who it is; 0x6A5764:
// v0 how much of it is seen
std::uint32_t versus_may(Cpu &c) { return here_now() && officer(c.r[3].w[0]) ? set(c.r[1], 1), 0 : 0; }
std::uint32_t versus_may_too(Cpu &c) { return here_now() && officer(c.r[2].w[0]) ? set(c.r[1], 1), 0 : 0; }
std::uint32_t versus_costume(Cpu &c, std::uint32_t step) {
    if (!here_now() || !ours(ld32(c.r[18].w[0]))) return 0;
    return set(c.r[3], (dw5::second_look(c.r[3].w[0]) ? 0 : 2) + 6 - step), 0;
}
std::uint32_t versus_before(Cpu &c) { return versus_costume(c, 5); }
std::uint32_t versus_after(Cpu &c) { return versus_costume(c, 1); }
std::uint32_t versus_lit(Cpu &c) { return here_now() && officer(ld32(c.r[20].w[0] + 0x3888)) ? set(c.r[2], dw5::second_look(c.r[2].w[0])), 0 : 0; }
std::uint32_t versus_dim(Cpu &c) { return here_now() && c.r[17].w[0] > 1 && officer(ld32(c.r[20].w[0] + 0x3888)) ? set(c.r[2], 0), 0 : 0; }

// The page shows a figure on a button, which it loads by its own lists: the 19 have none there. 0x6A9520: v0 whether the button does nothing just now (s2 whose turn it is);
// 0x6A93EC, 0x6A9864: the line of buttons is written anew when the kind of the chosen one changes (s6 who it was before, v1 whether it stays as it is); 0x1AE7B0: a3 is that line
std::uint32_t versus_figure(Cpu &c) {
    if (here_now() && ours(ld32(c.r[18].w[0]))) set(c.r[2], 1);
    return 0;
}
namespace {
std::uint32_t g_moved_to = 0;  // whom the line that comes now is for, when somebody has moved his cursor
}
std::uint32_t versus_same_kind(Cpu &c) {
    if (!here_now()) return 0;
    const auto kind = [](std::uint32_t who) { return who < kFirstCreated ? 0 : officer(who) ? 1 : 2; };
    const std::uint32_t now = ld32(kTable + ld32(c.r[18].w[0]) * 4);
    return g_moved_to = now, set(c.r[3], kind(now) == kind(c.r[22].w[0])), 0;
}
std::uint32_t versus_other_kind(Cpu &c) {
    if (here_now() && officer(c.r[22].w[0])) set(c.r[22], 0);
    return 0;
}
std::uint32_t versus_buttons(Cpu &c) {
    constexpr std::uint32_t kLine = kList + 0x50, kRoom = 0x50, kLines = 0x37AE30, kWith = 0x33, kWithout = 0x4B;  // the lines with and without the two buttons for the costumes, two of each
    const std::uint32_t moved = std::exchange(g_moved_to, 0u);
    if (!here_now() || !(ours(ld32(ld32(kPage) + kCursor)) || ours(ld32(ld32(kPage) + kCursor + 4)))) return 0;
    std::uint32_t text = c.r[7].w[0];
    for (std::uint32_t i = 0; i < 2; ++i)
        if (text == ld32(kLines + (kWithout + i) * 4)) text = ld32(kLines + (kWith + i) * 4);  // (when the page begins it takes everybody from 42 on for a created officer)
    if (text == c.r[7].w[0] && !officer(moved)) return 0;
    const std::string line = reinterpret_cast<const char *>(g_ram + text);
    const std::size_t from = line.find("\x1bMD");  // the square button
    if (from == std::string::npos) return 0;
    const std::size_t to = line.find('\x1b', from + 1);
    const std::string now = line.substr(0, from) + (to == std::string::npos ? "" : line.substr(to));
    if (now.size() >= kRoom) return 0;
    std::memcpy(g_ram + kLine, now.c_str(), now.size() + 1);
    return set(c.r[7], kLine), 0;
}

// 0x2234F4: the picture with the name of player s1 for the result is at s4, s3 and s2 are who they are; the one for all created officers has been taken for the 19. XL's pictures have the same letters
// in the same shades on 160 x 64 dots, these are 136 x 48
std::uint32_t versus_name(Cpu &c) {
    constexpr std::uint32_t kTheirs = 160, kHere = 136, kLines = 48, kAside = (kTheirs - kHere) / 2, kAbove = 9, kHead = 0x40;
    const std::uint32_t k = c.r[c.r[17].w[0] ? 18 : 19].w[0] - dw5::kEmpiresRecord, at = c.r[20].w[0] + kHead;
    if (k >= dw5::kOfSw1 || !dw5::on()) return 0;
    const std::uint8_t *name = dw5::narrow_name_of(k);
    for (std::uint32_t y = 0; y < kLines; ++y) std::memcpy(g_ram + at + y * kHere / 2, name + ((y + kAbove) * kTheirs + kAside) / 2, kHere / 2);
    return 0;
}

// 0x21FD90, 0x21FE10: how often somebody (a1) has won and lost is written or asked for. The table, which is on the card, has 46 rows for each kind of fight, and behind it is something else: nothing is
// kept for the 19
std::uint32_t versus_counted(Cpu &c) { return officer(c.r[5].w[0]) ? c.r[31].w[0] | 1u : 0; }
std::uint32_t versus_count(Cpu &c) { return officer(c.r[5].w[0]) ? set(c.r[2], 0), c.r[31].w[0] | 1u : 0; }

}  // namespace dw4ce::samurai
