// More bodyguard units than the four of Xtreme Legends: sixteen, all on one page in BODYGUARD EDIT.
//
// The game reads and writes a unit only through 0x13B7A0 (its number -> its 96 bytes), and what a story or an interrupted battle keeps is that number. So the others are units with
// numbers of their own, 8 to 19 (behind the names of 8 to 19, 0x1A4 and on, nobody else has names; 4 to 7 would be those of Samurai Warriors), and nobody changes places with anybody.
// Their bytes lie at own::kUnits and in a file beside the memory card, written whenever the game writes its own.
//
// The eight names of each unit are lines in a picture with room for four units. A place in it is given to whoever is to be drawn; those the players have in the battle keep theirs.

#include "dw4ce_guards.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::guards {

using namespace ps2;
using namespace draw;

namespace {

constexpr std::uint32_t kReturn = 1u, kPages = 4, kRows = 4, kFirst = 8, kMore = (kPages - 1) * kRows, kSize = 0x60, kNameSize = 9, kNobody = ~0u;
constexpr std::uint32_t kGames = 0x4643F8, kFirstName = 0x164, kNames = 8;
constexpr std::uint32_t kOurs = own::kUnits.at, kMark = kOurs, kPageAt = kOurs + 4, kPlaces = kOurs + 0x10, kUnits = kOurs + 0x100, kPackets = kOurs + 0x800, kPacketSize = 0x3C00;  // kPlaces: whose names stand in each
constexpr std::uint32_t kMagic = 0x53445247, kVersion = 1;
constexpr std::uint32_t kChosen = 0x46EEC1, kChosenSize = 0x20, kPlayersHere = 0x3626CC;
constexpr std::uint32_t kEditPage = 0x3631D4, kRow = 0x6745, kMayChange = 0x6744, kShown = 0x6748, kAlpha = 0x6746, kMoving = 0x6740, kPressed = 0x362D18, kRepeated = 0x362D1C;
constexpr std::uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80;
static_assert(kUnits + kMore * kSize <= kPackets && kPackets + 2 * kPacketSize <= own::kUnits.end);

std::uint32_t g_painting = kNobody;  // the unit whose names are being painted: every other question for a unit is about this one

bool on() { return complete_edition() && !chosen().original && running() == Game::Xl; }
bool edit_here() { return ld32(0x626630) == 0x27BDFFD0u && ld32(0x6260B0) == 0x27BDFFB0u && ld32(0x625640) == 0x27BDFEC0u; }  // the editor's overlay is loaded; the others have other code there
std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".guards"; }

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t at(std::uint32_t unit) { return unit < kRows ? kGames + unit * kSize : kUnits + (unit - kFirst) % kMore * kSize; }

// The game's own four as they are on a new card (0x1FEAB0), under other names
void fresh(const Cpu &c) {
    std::vector<std::uint8_t> was(kRows * kSize);
    std::memcpy(was.data(), g_ram + kGames, was.size());
    Guest g(c);
    g.call(0x1FEAB0);
    for (std::uint32_t i = 0; i < kMore; ++i) {
        std::uint8_t *to = g_ram + kUnits + i * kSize;
        std::memcpy(to, g_ram + kGames + i % kRows * kSize, kSize);
        const std::string number = " " + std::to_string(i / kRows + 2);
        const std::size_t name = std::min<std::size_t>(strnlen(reinterpret_cast<const char *>(to), kNameSize - 1), kNameSize - 1 - number.size());
        std::memset(to + name, 0, kNameSize - name), std::memcpy(to + name, number.data(), number.size());
    }
    std::memcpy(g_ram + kGames, was.data(), was.size());
}

// They are in memory; the first time from the file, or as on a new card
void ready(const Cpu &c) {
    if (ld32(kMark) == kMagic) return;
    st32(kMark, kMagic);  // the row chosen in BODYGUARD EDIT stays: after a unit is saved the card is read again
    for (std::uint32_t i = 0; i < kRows; ++i) st32(kPlaces + 4 * i, i);
    std::uint32_t head[4] = {};
    std::vector<std::uint8_t> units(kMore * kSize);
    bool there = false;
    files::settle();
    if (std::FILE *in = path().empty() ? nullptr : os::open(path(), "rb")) {
        there = std::fread(head, 1, sizeof head, in) == sizeof head && head[0] == kMagic && head[1] == kVersion && head[2] == kMore && std::fread(units.data(), 1, units.size(), in) == units.size();
        std::fclose(in);
    }
    if (there) std::memcpy(g_ram + kUnits, units.data(), units.size());
    else fresh(c);
    std::fprintf(stderr, "[guards] %u more bodyguard units, %s\n", kMore, there ? "from the file" : "new");
}

std::uint32_t page() { return ld32(kMark) == kMagic ? ld32(kPageAt) % kPages : 0; }
std::uint32_t on_page(std::uint32_t row) { return page() ? kFirst + (page() - 1) * kRows + row : row; }
std::uint32_t meant(std::uint32_t unit) { return unit < kRows ? on_page(unit) : unit; }  // only BODYGUARD EDIT has another page than the first

bool in_battle(std::uint32_t unit) {
    for (std::uint32_t player = 0; player < 2; ++player)
        if (ld32(kPlayersHere) >> player & 1 && ld8(kChosen + player * kChosenSize) == unit) return true;
    return false;
}

// In which of the four places of the picture this unit's names stand; they are painted when they do not
std::uint32_t place_of(const Cpu &c, std::uint32_t unit) {
    for (std::uint32_t i = 0; i < kRows; ++i)
        if (ld32(kPlaces + 4 * i) == unit) return i;
    std::uint32_t place = unit % kRows;
    for (std::uint32_t i = 0; i < kRows && in_battle(ld32(kPlaces + 4 * place)); ++i) place = (place + 1) % kRows;
    st32(kPlaces + 4 * place, unit), g_painting = unit;
    for (std::uint32_t i = 0; i < kNames; ++i) {
        Guest g(c);
        g.arg(0, kFirstName + place * kNames + i), g.call(0x138C60);
    }
    g_painting = kNobody;
    return place;
}

int width(const std::string &s) {
    int w = 0;
    for (const char ch : s) w += static_cast<int>(ld32(0x300600 + (static_cast<std::uint8_t>(ch) - 32u) * 4)) + 1;
    return w;
}

}  // namespace

void forget() { st32(kMark, 0); }  // the card is read, or what was saved last is taken: the file belongs to it
void main_menu() {
    if (ld32(kMark) == kMagic) st32(kPageAt, 0);
}
void written() {
    if (!on() || ld32(kMark) != kMagic || path().empty()) return;
    std::vector<std::uint8_t> file(16 + kMore * kSize);
    const std::uint32_t head[4] = {kMagic, kVersion, kMore, 0};
    std::memcpy(file.data(), head, sizeof head), std::memcpy(file.data() + 16, g_ram + kUnits, kMore * kSize);
    files::keep(path(), std::move(file));
}

// 0x13B7A0: where the 96 bytes of unit a0 are
std::uint32_t unit_at(Cpu &c) {
    const std::uint32_t unit = c.r[4].w[0];
    if (!on()) return unit < kRows ? 0 : (set(c.r[2], kGames + unit % kRows * kSize), c.r[31].w[0] | kReturn);
    if (g_painting == kNobody && unit < kRows && !page()) return 0;
    ready(c);
    set(c.r[2], at(g_painting != kNobody ? g_painting : meant(unit)));
    return c.r[31].w[0] | kReturn;
}

// 0x24F670, before a battle: player a0 wants the next unit (a1), or the one before. The other player has one of his own
std::uint32_t next(Cpu &c) {
    if (!on()) return 0;
    ready(c);
    const std::uint32_t player = c.r[4].w[0] & 1, all = kPages * kRows, is = ld8(kChosen + player * kChosenSize), way = c.r[5].w[0] ? 1u : all - 1;
    const bool two = (ld32(kPlayersHere) & 3) == 3;
    const auto place = [](std::uint32_t unit) { return unit < kRows ? unit : (unit - kFirst + kRows) % (kPages * kRows); };
    const auto unit = [](std::uint32_t n) { return n < kRows ? n : n - kRows + kFirst; };
    std::uint32_t to = unit((place(is) + way) % all);
    if (two && to == ld8(kChosen + (player ^ 1) * kChosenSize)) to = unit((place(to) + way) % all);
    Guest g(c);
    g.arg(0, player), g.arg(1, to), g.arg(2, 1), g.call(0x14E570);
    set(c.r[2], 1);
    return c.r[31].w[0] | kReturn;
}

// 0x1386B0, 0x138830, 0x1389A0, 0x138B20: a name is drawn, a1 which. One of a unit's: from the place its names have now
void name_drawn(Cpu &c) {
    const std::uint32_t n = c.r[5].w[0] - kFirstName, unit = n / kNames;
    if (!on() || n >= (kFirst + kMore) * kNames || (unit >= kRows && unit < kFirst)) return;
    ready(c);
    set(c.r[5], kFirstName + place_of(c, meant(unit)) * kNames + n % kNames);
}
// 0x138C60: the game paints a name itself, one by one
void name_painted(Cpu &c) {
    const std::uint32_t n = c.r[4].w[0] - kFirstName;
    if (on() && g_painting == kNobody && n < kRows * kNames && ld32(kMark) == kMagic) st32(kPlaces + n / kNames * 4, meant(n / kNames));
}

// 0x626630: BODYGUARD EDIT begins
std::uint32_t edit_begins(Cpu &c) {
    if (on() && edit_here()) ready(c), st32(kPageAt, 0);
    return 0;
}
// 0x6260B0: the page looks at the buttons. All sixteen stand there in four rows of four; the game knows four, one below the other: those are a row here. Left and right are its
// up and down, and go on in the next row at the end; up and down change the row
std::uint32_t edit_input(Cpu &c) {
    if (!on() || !edit_here()) return 0;
    const std::uint32_t p = ld32(kEditPage), moved = ld32(kRepeated), place = p ? ld8(p + kRow) : 4;
    if (place >= kRows || ld32(kPressed) & 0x5000 || !(moved & (kUp | kRight | kDown | kLeft))) return 0;
    const bool left = moved & kLeft, right = moved & kRight, up = moved & kUp;
    if (left || right) st32(kRepeated, left ? kUp : kDown);
    if ((left && place > 0) || (right && place < kRows - 1)) return 0;
    ready(c);
    st32(kPageAt, (page() + (left || (up && !right) ? kPages - 1 : 1)) % kPages);
    for (std::uint32_t i = 0; i < 5; ++i) {  // whoever stands there goes; the game brings the next one, but looks for him in the new row
        Guest g(c);
        g.arg(0, i), g.arg(1, 0), g.call(0x62C200);
    }
    std::uint32_t may = 0;
    for (std::uint32_t i = 0; i < kRows; ++i) {
        Guest g(c);
        g.arg(0, on_page(i));
        if (!g.call(0x13B4F0)) may |= 1u << i;
    }
    st8(p + kMayChange, static_cast<std::uint8_t>(may));
    if (!left && !right) st8(p + kRow, static_cast<std::uint8_t>((place + kRows - 1) % kRows)), st32(kRepeated, kDown);
    return 0;
}
// 0x624EE0: where the game's own four large shields are (a0: how far to the right, one number for each). Out of the picture
std::uint32_t edit_places(Cpu &c) {
    const std::uint32_t p = on() && edit_here() ? ld32(kEditPage) : 0;
    if (!p) return 0;
    for (std::uint32_t i = 0; i < kRows; ++i) st32(c.r[4].w[0] + 4 * i, static_cast<std::uint32_t>(-700)), st8(p + kMoving + i, 0);
    return c.r[31].w[0] | kReturn;
}
// 0x625640: the page is drawn. The sixteen shields are the game's own, with its light on the one chosen; it has pictures of the digits 1 to 4 only, so the numbers are in its letters
std::uint32_t edit_drawn(Cpu &c) {
    const std::uint32_t p = on() && edit_here() ? ld32(kEditPage) : 0;
    if (!p) return 0;
    ready(c);
    Guest shown(c);
    shown.arg(0, 9);
    if (!shown.call(0x61D060)) return 0;
    for (const std::uint32_t picture : {0x12u, 0x13u}) {
        Guest g(c);
        g.arg(0, draw_list()), g.arg(1, picture), g.call(0x61D690);
    }
    constexpr int kAcross = 56, kDown4 = 57, kWide = 58, kHigh = 62, kLeftEdge = 10, kTop = 54, kDepth = 0xFFC5;
    const std::uint32_t pieces = p + (ld32(kBuffer) & 1) * 0x490 + 0x3640, alpha = std::min<std::uint32_t>(ld8(p + kAlpha), 0x80), chosen = page() * kRows + std::min<std::uint32_t>(ld8(p + kRow), kRows - 1);
    Packet packet(kPackets + (ld32(kBuffer) & 1) * kPacketSize);
    for (std::uint32_t i = 0; i < kPages * kRows; ++i) {
        const Box to{kLeftEdge + static_cast<int>(i % kRows) * kAcross, kTop + static_cast<int>(i / kRows) * kDown4, kWide, kHigh};
        sprite(packet, ld64(pieces + 0x68), {0, 0, 128, 136}, to, alpha, kDepth, true);
        if (i == chosen) sprite(packet, ld64(pieces + 0x2A8), {0, 0, 128, 136}, to, alpha, kDepth, true);
        const std::string number = std::to_string(i + 1);
        const int x = to.x + (kWide - width(number)) / 2, y = to.y + kHigh / 2 - 10;
        text(packet, number, x + 2, y + 2, 60, alpha, kDepth + 1, 0);
        text(packet, number, x, y, 60, alpha, kDepth + 2, i == chosen ? 0x20C8E8 : 0x808080);
    }
    link(packet.start, packet.close());
    return 0;
}

}  // namespace dw4ce::guards
