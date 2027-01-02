// DW2 MODE: where the player is in it. The entry in the main menu (dw4ce_mainmenu.cpp) leads into Free Mode, and where that lets the stage be chosen (0x25CA30)
// stands the timeline: the eight battles of Dynasty Warriors 2 in the order of their years, each one open when the one before it has been won, with either side.
// All after that is Free Mode's own: the characters, the map, the battle, the results. Behind these the timeline comes back.
//
// What one sees: the paintings of Dynasty Warriors 2, one for each battle; the names as this game letters them; the halberd of its main menu. All of it comes
// out of dw2.bin, which is made on the player's PC. What has been won is kept beside the memory card (<card>.dw2).

#include "dw4ce_dw2.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_loot.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <utility>
#include <vector>

namespace dw4ce::dw2 {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u;
constexpr int kEight = 8;
void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }

// The battles by their years. For each side: who leads it, whose army that is, and the battle of this game with the same name and the same side, which lends
// its name, the names of the sides and how hard it is
// The colour of an army is that of the uniforms its soldiers wear in these battles (KINGDOMS in mods/build_dw2_armies.py), whichever side the player is on
enum Colour : std::uint8_t { wei, wu, shu, yellow, purple };
struct Shade {
    std::uint32_t plain, bright, glow;  // of its words, of the chosen one's, and of the glow behind that (blue, green, red)
};
constexpr Shade kShades[] = {{0xD09860, 0xF0D8C0, 0x804C32}, {0x5858D8, 0xC8C8F0, 0x302090}, {0x60B868, 0xC8E8CC, 0x307030}, {0x48B8D0, 0xC0E8F0, 0x186878}, {0xC878B0, 0xF0D0E8, 0x803868}};
struct Side {
    const char *leader, *army;
    std::uint8_t battle;
    Colour colour;
};
constexpr struct {
    int year;
    Side sides[2];
} kBattles[kEight] = {
    {184, {{"He Jin", "Han Forces", 0x20, purple}, {"Zhang Jiao", "Yellow Turbans", 0x21, yellow}}},
    {191, {{"Yuan Shao", "Allied Forces", 0x30, yellow}, {"Dong Zhuo", "Dong Zhuo's Forces", 0x31, purple}}},
    {200, {{"Cao Cao", "Cao Cao's Forces", 0x18, wei}, {"Yuan Shao", "Yuan Shao's Forces", 0x19, yellow}}},
    {208, {{"Liu Bei", "Liu Bei's Forces", 0x56, shu}, {"Cao Cao", "Cao Cao's Forces", 0x55, wei}}},
    {208, {{"Sun Quan", "Allied Forces", 0x44, wu}, {"Cao Cao", "Cao Cao's Forces", 0x43, wei}}},
    {215, {{"Sun Quan", "Wu Forces", 0x0A, wu}, {"Cao Cao", "Wei Forces", 0x09, wei}}},
    {222, {{"Sun Quan", "Wu Forces", 0x00, wu}, {"Liu Bei", "Shu Forces", 0x01, shu}}},
    {234, {{"Liu Bei", "Shu Forces", 0x07, shu}, {"Cao Cao", "Wei Forces", 0x06, wei}}},
};

// ---------------------------------------------------------------- what is kept
struct Kept {
    char mark[4] = {'D', 'W', '2', 'M'};
    std::uint32_t version = 1;
    std::uint8_t won[kEight]{};       // bit 0 and 1: with that side
    std::uint8_t stage = 0, side = 0; // where the page stood
    std::uint8_t middle = 0, middle_stage = 0, middle_side = 0;  // the battle that was saved in the middle is one of these
    std::uint8_t rules = 0;           // what its events were numbered by: 0 up to 1.29.1, 1 since (mods/build_dw2_armies.py)
    std::uint8_t more[2]{};
} g_kept;
bool g_old_battle = false;            // a battle of 0 goes on
std::string g_file;
std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".dw2"; }
void load() {
    if (g_file == path()) return;
    g_file = path(), g_kept = {};
    std::FILE *f = g_file.empty() ? nullptr : (files::settle(), os::open(g_file, "rb"));
    if (!f) return;
    Kept k;
    if (std::fread(&k, sizeof k, 1, f) == 1 && !std::memcmp(k.mark, "DW2M", 4) && k.version == 1 && k.stage < kEight && k.middle_stage < kEight) k.side &= 1, k.middle_side &= 1, g_kept = k;
    std::fclose(f);
}
void save() {
    if (path().empty()) return;
    std::vector<std::uint8_t> file(sizeof g_kept);
    std::memcpy(file.data(), &g_kept, sizeof g_kept);
    files::keep(path(), std::move(file));
}
bool open_now(int stage) {
    static const bool all = std::getenv("DW4_DW2_ALL") != nullptr;  // for tests: every battle is open
    return all || stage == 0 || g_kept.won[stage - 1] != 0;
}

// ---------------------------------------------------------------- where the player is
bool g_again = false;       // a battle was fought to its end: the timeline comes back
bool g_menu_has_it = false; // the entry of the main menu that was chosen last is ours

// ---------------------------------------------------------------- the page
constexpr std::uint32_t kBlocks = own::kDw2.at + 0x400, kBlock = 0x140, kPackets = own::kDw2.at + 0x2000, kPacketRoom = 0x7000;
constexpr std::uint32_t kPressed = 0x362D18, kRepeated = 0x362D1C;
constexpr std::uint32_t kModeText = 0x352DED;
constexpr std::uint32_t kReset = 0x362D10;  // not 0: Select and Start, out of everything to the main menu
constexpr std::uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kTriangle = 0x1000, kCross = 0x4000;
struct Page {
    bool open = false;
    int step = 0;           // 0 comes, 1 is there, 2 goes, 3 waits until the card is done with it
    std::uint32_t back = 0, out = 0, pictures = 0;
    int count = 0;
    int stage = 0, side = 0, before = 0;
    int since = 100;        // pictures since another battle was chosen
    int waits = 0, time = 0;
    float slide = 0;        // the frame goes from one to the next
    bool chosen = false;
    bool picking = false;   // the battle is chosen, now the side is, as in Free Mode
    std::array<std::uint64_t, kEight> painting{}, name{};
    std::uint64_t halberd = 0;
    std::array<int, kEight> name_left{};  // where the letters begin in each: they stand in the middle of their pictures
} g_page;

void sound(const Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(0x19A800);
}

constexpr std::uint32_t kWeaponSheet = 0x3100;
// All pictures of the page into the console's memory, and the way for each to the card's
bool take_pictures(const Cpu &c) {
    Page &p = g_page;
    std::vector<std::vector<std::uint8_t>> all;
    std::size_t room = 0;
    for (int s = 0; s < kEight; ++s) {
        all.push_back(page_file(s));
        if (all.back().size() < 16) return false;
        room += all.back().size();
    }
    Guest g(c);
    g.arg(0, 16), g.arg(1, static_cast<std::uint32_t>(room));
    p.pictures = g.call(0x12E5D0);
    if (!p.pictures) {
        std::fprintf(stderr, "[dw2] no room for the pictures of the timeline\n");
        return false;
    }
    std::uint32_t to = p.pictures, place = 0x2300, colours = 0x3D40, block = kBlocks, names = 0;
    p.count = 0;
    for (int s = 0; s < kEight; ++s) {
        const auto &file = all[static_cast<std::size_t>(s)];
        std::uint32_t head[4];
        std::memcpy(head, file.data(), sizeof head);
        std::size_t from = sizeof head;
        for (std::uint32_t k = 0; k < std::min<std::uint32_t>(head[0], 3); ++k) {
            const std::uint32_t size = head[1 + k] * 16;
            if (from + size > file.size()) return false;
            for (std::uint32_t i = 0; i < size; i += 8) {
                std::uint64_t v;
                std::memcpy(&v, file.data() + from + i, 8), st64(to + i, v);
            }
            for (std::uint32_t i = 0; i < kBlock; i += 8) st64(block + i, 0);
            // A name is 144 x 24 dots of 4 bits, a quarter of its two pages: four of them lie below one another there, 4 and 16 blocks on
            constexpr std::uint32_t kQuarter[] = {0, 4, 16, 20};
            const std::uint32_t here = place, quarter = static_cast<std::uint32_t>(s) % 4;
            if (k == 1 && !quarter) names = place;
            g.arg(0, block), g.arg(1, to), g.arg(2, k == 1 ? names + kQuarter[quarter] : place), g.arg(3, colours), g.call(0x133240);
            g.arg(0, block), g.arg(1, 1), place = g.call(0x133060);
            g.arg(0, block), g.arg(1, 1), colours = g.call(0x133020);
            if (k == 1 && quarter) place = here;
            (k == 0 ? p.painting[static_cast<std::size_t>(s)] : k == 1 ? p.name[static_cast<std::size_t>(s)] : p.halberd) = ld64(block + 0x110);
            if (k == 1) {
                const std::uint32_t dots = to + 16 + ld16(to + 28), clut = dots + ld32(to + 24), wide = ld16(to + 36), high = ld16(to + 38);
                int left = 0;
                for (bool letters = false; left < static_cast<int>(wide); ++left) {
                    for (std::uint32_t y = 0; y < high; ++y) {
                        const std::uint32_t v = ld8(dots + y * wide + static_cast<std::uint32_t>(left)), n = (v & 0xE7) | (v & 8) << 1 | (v & 16) >> 1;
                        letters |= ld8(clut + n * 4 + 3) > 100 && ld8(clut + n * 4) > 100;
                    }
                    if (letters) break;
                }
                p.name_left[static_cast<std::size_t>(s)] = ld8(to + 35) == 5 ? left : 0;
            }
            from += size, to += size, block += kBlock, ++p.count;
        }
    }
    std::fprintf(stderr, "[dw2] timeline: %d pictures, %u KB, the card's memory up to %X, colours up to %X\n", p.count, static_cast<unsigned>(room / 1024), place, colours);
    // From 0x3100 on lies the sheet with the pictures of all weapons, which the game sends when it starts and never again (0x1C8CB0): up to 1.23 the last paintings
    // lay on it, and from the first look at the timeline on weapons had garbled colours, in every mode, until the game was started anew
    if (place > kWeaponSheet) std::fprintf(stderr, "[dw2] the pictures of the timeline do not fit before the weapons\n");
    return place <= kWeaponSheet && colours <= 0x4000;
}

// A piece of a picture turned round, left for right
void turned(draw::Packet &t, std::uint64_t picture, draw::Box from, draw::Box to, std::uint32_t alpha, int z, bool smooth, std::uint32_t colour) {
    draw::sprite(t, picture, from, to, alpha, z, smooth, colour);
    const std::uint64_t a = ld64(t.at - 32), b = ld64(t.at - 16);
    st64(t.at - 32, (a & ~0xFFFFull) | (b & 0xFFFF)), st64(t.at - 16, (b & ~0xFFFFull) | (a & 0xFFFF));
}

// In 16:9 the picture is shown a third wider, so all that has a shape of its own is drawn as much narrower here; the page knows its places itself (dw4ce_wide.cpp
// leaves it alone)
constexpr int kFirst = 24, kShaft = 371;
bool wide() { return g_options.widescreen; }
int across() { return wide() ? 64 : 60; }
int thumb() { return wide() ? 50 : 55; }
int thumb_high() { return wide() ? 46 : 39; }
int narrow(int w) { return wide() ? w * 3 / 4 : w; }
int thumb_x(int i) { return kFirst + i * across(); }
void words(draw::Packet &t, const std::string &s, int x, int y, int room, int z, std::uint32_t colour) {
    draw::line(t, s, x, y, narrow(std::min(pieces::width_of(s), room)), 0x80, z, colour);
}

// Two marks out of the sheet with the pieces of every page and battle (1,024 x 256 at 0x39C0), each with the colours it is drawn in: the star that stands beside the names
// of great officers, here for a victory, and the cross, here for a battle that is not open yet. (The game has no picture for a victory, only words.)
constexpr std::uint64_t in_sheet(std::uint64_t colours) { return 0x39C0ull | 16ull << 14 | 0x14ull << 20 | 10ull << 26 | 8ull << 30 | 1ull << 34 | colours << 37 | 1ull << 61; }
constexpr std::uint32_t kGreen = 0x40D048;
void star(draw::Packet &t, int x, int y, int size, std::uint32_t colour) { draw::sprite(t, in_sheet(0x3F23), {248, 152, 8, 8}, {x, y, narrow(size), size}, 0x80, 0xFFC0, true, colour); }
void draw_page(const Cpu &c) {
    using namespace draw;
    Page &p = g_page;
    const std::uint32_t mine = kPackets + (ld32(kBuffer) & 1) * kPacketRoom;
    if (p.time < 3)  // the pictures stay in the card's memory; the first two times both halves of the drawing list bring them
        for (int i = 0; i < p.count; ++i) upload(kBlocks + static_cast<std::uint32_t>(i) * kBlock);
    constexpr int kZ = 0xFFC0;
    constexpr std::uint32_t kPlain = 0x808080, kBright = 0xE0E0E0, kGold = 0x40A0C0, kGrey = 0x505050;
    // Everything on it is the game's own: the paintings are Dynasty Warriors 2's; names, halberd, font, windows, glow and dots this game's. Its pieces for the picture lie
    // first in the memory (0 the glow of the box, 0x100 the box, 0x900 and 0x1100 the two windows, 0x1900 the glow of the timeline), then our packets
    Packet t(mine + 0x1A00);
    const auto at = [](const auto &a, int i) { return a[static_cast<std::size_t>(i)]; };
    const bool open = open_now(p.stage);
    // behind everything the painting, which fades over from the one before
    const auto backdrop = [&](int s, std::uint32_t alpha) {
        const std::uint32_t light = open_now(s) ? 0x6C6C6C : 0x202020;
        sprite(t, at(p.painting, s), wide() ? Box{0, 22, 320, 168} : Box{0, 0, 320, 224}, {0, 0, 640, 448}, alpha, kZ, true, light);
    };
    if (p.since < 16) backdrop(p.before, 0x80);
    backdrop(p.stage, static_cast<std::uint32_t>(std::min(p.since, 16) * 8));
    pieces::put(c, t.start, t.close());
    pieces::window(c, mine + 0x900, -40, 20, 720, 108), pieces::window(c, mine + 0x1100, -40, 278, 720, 126);
    p.slide += (static_cast<float>(p.stage) - p.slide) * 0.3f;
    if (open) {
        const int middle_of = static_cast<int>(static_cast<float>(kFirst) + p.slide * static_cast<float>(across())) + thumb() / 2, wide_as = thumb() + narrow(84);
        pieces::glow(c, mine + 0x1900, middle_of - wide_as / 2, 355 - thumb_high() - 40, wide_as, thumb_high() + 56, 0x80);
    }
    t = Packet((t.at + 0x3F) & ~0x3Fu);

    sprite(t, at(p.name, p.stage), {0, 0, 144, 24}, {40 - narrow(at(p.name_left, p.stage) * 7 / 4), 30, narrow(252), 42}, 0x80, kZ, true, open ? 0x808080 : 0x484848);
    const std::string year = "A.D. " + std::to_string(kBattles[p.stage].year);
    words(t, year, 604 - narrow(pieces::width_of(year)), 42, 200, kZ, kGold);
    if (open) {
        for (int i = 0; i < 2; ++i) {
            const Side &who = kBattles[p.stage].sides[i];
            words(t, who.leader, 40, 78 + i * 22, 126, kZ, kShades[who.colour].plain), words(t, who.army, 40 + narrow(136), 78 + i * 22, 200, kZ, kShades[who.colour].plain);
            if (g_kept.won[p.stage] >> i & 1) star(t, 40 + narrow(144 + std::min(pieces::width_of(who.army), 200)), 80 + i * 22, 16, kGreen);
        }
    } else sprite(t, in_sheet(0x3F16), {1000, 96, 18, 18}, {40, 82, narrow(24), 24}, 0x80, kZ, true, 0xA0A0FF);

    // the halberd: its shaft as long as the eight, bright as far as history has come, its head at the end of it
    int reached = 0;
    while (reached + 1 < kEight && open_now(reached + 1)) ++reached;
    const int middle = thumb_x(reached) + thumb() / 2, last = thumb_x(kEight - 1) + 24;
    const auto shaft = [&](int from, int to, std::uint32_t light) {
        for (int x = from; x < to; x += 72) {
            const int w = std::min(72, to - x);
            sprite(t, p.halberd, {438, 79, w, 19}, {x, kShaft - 4, w, 8}, 0x80, kZ, true, light);
        }
    };
    shaft(0, middle, 0x909090), shaft(middle, last, 0x383838);
    const bool end = reached == kEight - 1;
    // (turned round, so that it points to where time goes)
    turned(t, p.halberd, {0, 0, 438, 190}, {last - 1, kShaft - 37, narrow(170), 80}, 0x80, kZ, true, end ? 0x909090 : 0x404040);

    // the frame goes over from one to the other
    for (int turn = 0; turn < 2; ++turn)
        for (int i = 0; i < kEight; ++i) {
            const float near = std::max(0.0f, 1.0f - std::fabs(p.slide - static_cast<float>(i)));
            if ((i == p.stage) != (turn == 1)) continue;  // the chosen one lies over its neighbours
            const int more = static_cast<int>(near * 24), w = thumb() + narrow(more), h = thumb_high() + more * 7 / 10, x = thumb_x(i) - narrow(more) / 2, y = 355 - thumb_high() - more;
            const bool can = open_now(i);
            sprite(t, at(p.painting, i), {0, 0, 320, 224}, {x + 1, y + 1, w - 2, h - 2}, 0x80, kZ, true, !can ? 0x202020 : i == p.stage ? 0x909090 : 0x686868);
            const int knot = thumb_x(i) + thumb() / 2;
            const std::string number = std::to_string(kBattles[i].year);
            words(t, number, knot - narrow(pieces::width_of(number)) / 2, 384, 60, kZ, !can ? kGrey : i == p.stage ? kBright : kGold);
            // won: a star for each side, in the colour of its army
            for (int s = 0; s < 2; ++s)
                if (g_kept.won[i] >> s & 1) star(t, g_kept.won[i] == 3 ? knot - narrow(16) + s * narrow(17) : knot - narrow(15) / 2, kShaft - 8, 15, kShades[kBattles[i].sides[s].colour].plain);
        }
    pieces::put(c, t.start, t.close());
    if (!p.picking) return;
    // The battle is chosen: a box asks for the side
    const int w = narrow(360), x = 320 - w / 2, y = 150;
    pieces::window(c, mine + 0x100, x, y, w, 92);
    const Shade &chosen = kShades[kBattles[p.stage].sides[p.side].colour];
    pieces::glow(c, mine, x + narrow(8), y + 16 + p.side * 32, w - narrow(16), 28, 0x80);
    st32(mine + 16 + 0x68, chosen.glow | 0x80000000u);
    Packet b((t.at + 0x3F) & ~0x3Fu);
    for (int i = 0; i < 2; ++i) {
        const Side &who = kBattles[p.stage].sides[i];
        const std::uint32_t colour = i == p.side ? kShades[who.colour].bright : kShades[who.colour].plain;
        words(b, who.army, x + narrow(30), y + 20 + i * 32, 190, kZ, colour), words(b, who.leader, x + narrow(232), y + 20 + i * 32, 100, kZ, colour);
        if (g_kept.won[p.stage] >> i & 1) star(b, x + narrow(334), y + 22 + i * 32, 16, kGreen);
    }
    pieces::put(c, b.start, b.close());
    if (b.at > mine + kPacketRoom) std::fprintf(stderr, "[dw2] the timeline needs more room: %X\n", b.at - mine);
}

}  // namespace

// 0x25CA30: Free Mode lets the stage be chosen, a0: where the battle goes. v0: 0 chosen, 2 back. The loop of the page, turned round: every picture ends in the
// game's routine that waits for the screen, and that comes back to here
std::uint32_t choose(Cpu &c) {
    if (static const char *battle = std::getenv("DW4_BATTLE"); battle && !now().on) {  // for tests: Free Mode goes straight into the battle of this number
        st32(c.r[4].w[0], static_cast<std::uint32_t>(std::strtoul(battle, nullptr, 0)));
        return set(c.r[2], 0), c.r[31].w[0] | kReturn;
    }
    if (!now().on) return 0;
    Page &p = g_page;
    Guest g(c);
    if (!p.open) {
        load();
        p = {}, p.back = c.r[31].w[0], p.out = c.r[4].w[0], p.stage = g_kept.stage, p.side = g_kept.side, p.before = p.stage, p.slide = static_cast<float>(p.stage);
        while (p.stage && !open_now(p.stage)) --p.stage;
        g_again = false;
        if (!take_pictures(c)) {
            if (p.pictures) g.arg(0, p.pictures), g.call(0x12E4B0);
            now().on = false;
            return set(c.r[2], 1), c.r[31].w[0] | kReturn;
        }
        p.open = true;
        g.arg(0, 0), g.arg(1, 16), g.arg(2, 0), g.call(0x1AE1B0);
        g.arg(0, 13), g.arg(1, 0xFFFE), g.arg(2, 0), g.call(0x1B0660);
    }
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated);
    const auto foot = [&] { g.arg(0, 13), g.arg(1, 0xFFFE), g.arg(2, 0), g.call(0x1B0660); };  // it asks for its words (help_text) only then
    const auto fade_out = [&] {
        g.arg(0, 1), g.arg(1, 16), g.arg(2, 0), g.call(0x1AE1B0);
        g.arg(0, 0), g.call(0x1B0A00);
    };
    if (p.step == 0 && g.call(0x1AE230)) p.step = 1;
    else if (p.step == 1) {
        const int next = std::clamp(p.stage + (repeated & kRight ? 1 : repeated & kLeft ? -1 : 0), 0, kEight - 1);
        if (ld32(kReset)) p.chosen = false, p.step = 2, fade_out();
        else if (p.picking && (pressed & kTriangle)) p.picking = false, foot(), sound(c, 4);
        else if (p.picking && (repeated & (kUp | kDown))) p.side ^= 1, sound(c, 0);
        else if (!p.picking && next != p.stage) p.before = p.stage, p.stage = next, p.since = 0, p.side = 0, sound(c, 0);
        else if (!p.picking && (pressed & kCross) && open_now(p.stage)) p.picking = true, foot(), sound(c, 2);
        else if ((pressed & kTriangle) || (p.picking && (pressed & kCross))) {
            p.chosen = (pressed & kTriangle) == 0, p.step = 2;
            sound(c, p.chosen ? 2 : 4), fade_out();
        }
    } else if (p.step == 2 && g.call(0x1AE230)) p.step = 3, p.waits = 3;
    else if (p.step == 3 && --p.waits <= 0) {
        p.open = false;
        g.arg(0, p.pictures), g.call(0x12E4B0);
        g.arg(0, 1), g.call(0x1B0A00);
        g_kept.stage = static_cast<std::uint8_t>(p.stage), g_kept.side = static_cast<std::uint8_t>(p.side), save();
        if (p.chosen) {
            const std::uint32_t battle = kBattles[p.stage].sides[p.side].battle;
            now().stage = p.stage, now().side = p.side;
            st32(p.out, battle);
            if (settings().stage_choice) loot::keep_stage(battle, ld8(0x336C80 + battle));
            std::fprintf(stderr, "[dw2] %llu: stage %d, side %d, as battle %u\n", static_cast<unsigned long long>(frame_count()), p.stage, p.side, battle);
        } else now().on = false;
        set(c.r[2], p.chosen ? 0 : 1);
        return p.back | kReturn;
    }
    ++p.since, ++p.time;
    g.call(0x1AE0D0);
    if (p.step < 3) draw_page(c);
    g.call(0x1B05D0), g.call(0x1B03F0);
    g.call(0x1ADF30);
    c.r[31].sd[0] = static_cast<std::int32_t>(ENTER(0x25CA30));
    return ENTER(0x12EC90);
}

// "FREE MODE" at the top of the pages is a text of the program; in this mode it says what it is
void mode_named() {
    static constexpr char kFree[16] = "FREE MODE", kOurs[16] = " DW2 MODE";
    if (!there()) return;
    for (std::uint32_t i = 0; i < 9; ++i) st8(kModeText + i, static_cast<std::uint8_t>(now().on ? kOurs[i] : kFree[i]));
}

// The line of buttons at the foot of our page
bool help_text(Cpu &c) {
    if (!g_page.open) return false;
    // what the pad does now: first the battle is chosen, then the side
    const std::string words = std::string(g_page.picking ? "\x1bMGSide" : "\x1bMFBattle") + "  \x1bMAEnter  \x1bMBBack";
    constexpr std::uint32_t kText = own::kDw2.at + 0x1F00;
    for (std::uint32_t i = 0; i <= words.size(); ++i) st8(kText + i, static_cast<std::uint8_t>(words[i]));
    set(c.r[7], kText);
    return true;
}

// 0x12E228: the main loop goes into Free Mode, s3 which kind: 5 from the beginning, 0xD a battle that was saved in the middle
std::uint32_t free_mode(Cpu &c) {
    load();
    if (c.r[19].w[0] == 0xD) {
        now() = {there() && g_kept.middle != 0, g_kept.middle_stage, g_kept.middle_side};
        g_old_battle = now().on && g_kept.rules == 0;
        if (now().on) std::fprintf(stderr, "[dw2] goes on with stage %d, side %d%s\n", now().stage, now().side, g_old_battle ? ", saved by an older version" : "");
    } else if (!g_again) now().on = there() && g_menu_has_it;
    g_menu_has_it = false;
    mode_named();
    return 0;
}

// 0x25C460: the results of a battle that was fought to its end
std::uint32_t results(Cpu &) {
    if (now().on) g_again = true;
    return 0;
}

// 0x12E2C0: one mode is over (s3), the next is s1
std::uint32_t mode_over(Cpu &c) {
    if (!now().on || (c.r[19].w[0] != 5 && c.r[19].w[0] != 0xD)) return 0;
    if (g_again && c.r[17].w[0] == 3) return c.r[17].sd[0] = 5, 0;
    now().on = g_again = false;
    mode_named();
    return 0;
}

// Select and Start on the pages behind a battle: the way is to the main menu then
// For tests (DW4_ARMIES=<frames>): where the armies of a battle are: for each side and army how many squads and people are left, their middle, and how many have which order
void tell_armies() {
    static const char *told = std::getenv("DW4_ARMIES");
    static const std::uint64_t every = told ? std::strtoull(told, nullptr, 10) : 0;
    if (!every || frame_count() % every || !ld32(0x3626B0)) return;
    int near = 0, states[2][16] = {};
    for (std::uint32_t i = 0; i < 255; ++i) {
        const std::uint32_t a = 0x490CF0 + i * 0x68;
        if (!ld8(a + 0x50)) continue;
        ++states[0][ld8(a + 0x64) & 15];
        for (std::uint32_t j = 0; j < 255; ++j) {
            const std::uint32_t b = 0x490CF0 + (j + 255) * 0x68;
            if (!ld8(b + 0x50)) continue;
            const float dx = std::bit_cast<float>(ld32(a + 0x10)) - std::bit_cast<float>(ld32(b + 0x10)), dz = std::bit_cast<float>(ld32(a + 0x14)) - std::bit_cast<float>(ld32(b + 0x14));
            if (dx * dx + dz * dz > 2500.0f * 2500.0f || ++near > 6) continue;
            for (const std::uint32_t q : {a, b}) {
                std::fprintf(stderr, "[near] frame %llu squad %u:", static_cast<unsigned long long>(frame_count()), (q - 0x490CF0) / 0x68);
                for (std::uint32_t o = 0; o < 0x68; o += 4) std::fprintf(stderr, " %08X", ld32(q + o));
                std::fputc('\n', stderr);
            }
        }
    }
    for (std::uint32_t j = 0; j < 255; ++j) if (const std::uint32_t b = 0x490CF0 + (j + 255) * 0x68; ld8(b + 0x50)) ++states[1][ld8(b + 0x64) & 15];
    std::fprintf(stderr, "[near] frame %llu: %d pairs closer than 2,500; states", static_cast<unsigned long long>(frame_count()), near);
    for (int k = 0; k < 2; ++k) for (int o = 0; o < 16; ++o) if (states[k][o]) std::fprintf(stderr, " %d/%d:%d", k, o, states[k][o]);
    std::fputc('\n', stderr);
    for (std::uint32_t k = 0; k < 2; ++k) {
        struct Army { int squads = 0, people = 0, order[10] = {}; double x = 0, z = 0; } armies[32];
        const std::uint32_t rows = ld32(0x3626B0 + 4 * k), n = std::min(ld32(0x3626A8 + 4 * k), 255u);
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint32_t at = 0x490CF0 + (i + k * 255) * 0x68, of = ld8(rows + i * 16 + 10);
            if (!ld8(at + 0x50) || of >= 32) continue;
            Army &a = armies[of];
            ++a.squads, a.people += ld8(at + 0x50), ++a.order[std::min<int>(ld8(rows + i * 16 + 11), 9)];
            a.x += std::bit_cast<float>(ld32(at + 0x10)), a.z += std::bit_cast<float>(ld32(at + 0x14));
        }
        for (int i = 0; i < 32; ++i)
            if (const Army &a = armies[i]; a.squads) {
                std::fprintf(stderr, "[armies] frame %llu side %u army %d: %d squads %d people at %.0f %.0f orders", static_cast<unsigned long long>(frame_count()), k, i, a.squads, a.people, a.x / a.squads, a.z / a.squads);
                for (int o = 0; o < 10; ++o) if (a.order[o]) std::fprintf(stderr, " %d:%d", o, a.order[o]);
                std::fputc('\n', stderr);
            }
    }
}

// For tests (DW4_DW2_CROSS=<file of lines "x z x z">): how many people have stepped over one of the lines nobody gets over, told every 600 frames (runs/dw2cross.sh)
void tell_crossings() {
    static const char *file = std::getenv("DW4_DW2_CROSS");
    if (!file || !now().on) return;
    struct Line { float ax, az, bx, bz; };
    static std::vector<Line> lines;
    static std::vector<std::array<float, 2>> was(1024);
    static int over = 0, steps = 0;
    if (lines.empty())
        if (std::FILE *f = std::fopen(file, "rb")) {
            Line l;
            while (std::fscanf(f, "%f %f %f %f", &l.ax, &l.az, &l.bx, &l.bz) == 4) lines.push_back(l);
            std::fclose(f);
        }
    for (std::uint32_t i = 0; i < people() && i < was.size(); ++i) {
        const std::uint32_t man = character(i);
        const float x = std::bit_cast<float>(ld32(man)), z = std::bit_cast<float>(ld32(man + 8)), px = was[i][0], pz = was[i][1];
        was[i] = {x, z};
        if (ld8(man + 0x1AE) == 0xFF || i == 0 || (x == px && z == pz) || std::hypot(x - px, z - pz) > 150) continue;
        ++steps;
        const auto side = [](float ax, float az, float bx, float bz, float cx, float cz) { return (bx - ax) * (cz - az) - (bz - az) * (cx - ax); };
        for (const Line &l : lines)
            if (side(l.ax, l.az, l.bx, l.bz, px, pz) * side(l.ax, l.az, l.bx, l.bz, x, z) < 0 && side(px, pz, x, z, l.ax, l.az) * side(px, pz, x, z, l.bx, l.bz) < 0) {
                if (++over <= 5) std::fprintf(stderr, "[cross] person %u, kind %u, action %u over a line at %.0f %.0f\n", i, ld32(man + 0x19C), ld16(man + 0x40), static_cast<double>(x), static_cast<double>(z));
                break;
            }
    }
    if (frame_count() % 600 == 0) std::fprintf(stderr, "[cross] frame %llu: %d steps over a line of %d steps, %zu lines\n", static_cast<unsigned long long>(frame_count()), over, steps, lines.size());
}

// For tests (DW4_DW2_PRESSED=<file of boxes "x z x z">): how many people run and stay where they are at a wall, and where, told every 300 frames (runs/dw2press.sh)
void tell_pressed() {
    static const char *file = std::getenv("DW4_DW2_PRESSED");
    if (!file || !now().on) return;
    struct Box { float ax, az, bx, bz; };
    static std::vector<Box> boxes;
    struct Was { float x, z; int moving; };
    static std::vector<Was> was(1024);
    static int pressed = 0, asked = 0;
    static std::map<std::uint32_t, int> moves;
    static std::map<std::pair<int, int>, int> places;
    if (boxes.empty())
        if (std::FILE *f = std::fopen(file, "rb")) {
            Box b;
            while (std::fscanf(f, "%f %f %f %f", &b.ax, &b.az, &b.bx, &b.bz) == 4) boxes.push_back(b);
            std::fclose(f);
        }
    if (frame_count() % 60) return;
    double sx = 0, sz = 0;
    int here = 0;
    for (std::uint32_t i = 1; i < people() && i < was.size(); ++i) {
        const std::uint32_t man = character(i);
        const float x = std::bit_cast<float>(ld32(man)), z = std::bit_cast<float>(ld32(man + 8)), px = was[i].x, pz = was[i].z;
        const std::uint32_t move = ld16(man + 0x40);
        was[i] = {x, z, static_cast<int>(move)};
        if (ld8(man + 0x1AE) == 0xFF || (x == 0 && z == 0)) continue;
        ++asked;
        if (std::hypot(x - px, z - pz) > 60) continue;
        for (const Box &b : boxes)
            if (x > b.ax - 110 && x < b.bx + 110 && z > b.az - 110 && z < b.bz + 110) {
                ++moves[move];
                if (move != 5) break;  // only who runs
                ++places[{static_cast<int>(x / 500) * 500, static_cast<int>(z / 1000) * 1000}];
                ++pressed, ++here, sx += x, sz += z;
                break;
            }
    }
    if (here >= 8) std::fprintf(stderr, "[pressed] frame %llu: %d at once, middle %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), here, sx / here, sz / here);
    if (frame_count() % 300 == 0) {
        std::fprintf(stderr, "[pressed] frame %llu: %d of %d so far, %zu boxes; moves", static_cast<unsigned long long>(frame_count()), pressed, asked, boxes.size());
        for (const auto &[m, n] : moves) if (n > 5) std::fprintf(stderr, " %u:%d", m, n);
        for (const auto &[at, n] : places) if (n > 3) std::fprintf(stderr, ", %d at %d %d", n, at.first, at.second);
        std::fputc('\n', stderr);
    }
}

void every_frame() {
    tell_pace();
    tell_armies();
    tell_crossings();
    tell_pressed();
    if (g_again && ld32(kReset)) g_again = false;
}

// The player's side has won
void won() {
    const int s = stage();
    if (s < 0) return;
    load();
    g_kept.won[s] = static_cast<std::uint8_t>(g_kept.won[s] | 1 << side());
    // the timeline stands on the next one then
    if (now().on && s + 1 < kEight && !g_kept.won[s + 1]) g_kept.stage = static_cast<std::uint8_t>(s + 1), g_kept.side = 0;
    save();
    std::fprintf(stderr, "[dw2] stage %d won with side %d\n", s, side());
}

// The battle is written down to be gone on with later
void middle_saved() {
    if (!there()) return;
    load();
    g_kept.middle = now().on, g_kept.middle_stage = static_cast<std::uint8_t>(now().stage), g_kept.middle_side = static_cast<std::uint8_t>(now().side), g_kept.rules = 1;
    save();
}

bool old_battle() { return std::exchange(g_old_battle, false); }
void chosen_in_menu(bool ours) { g_menu_has_it = ours; }
bool page_open() { return g_page.open && g_page.step < 3; }
void forget() {
    if (g_page.open) g_page.open = false;
    given_back();
}

}  // namespace dw4ce::dw2
