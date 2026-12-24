// One set of four edited officers for both games, made in Empires' editor.
//
// Both games let one make four officers, each in an editor and a save of its own. Empires' editor can do more: six figures instead of two, a voice, a
// type, and the moves of all 42 characters. It takes the officers of an Xtreme Legends save over once, when its own save is made, and never again. So
// somebody made outside of Empire Mode stood in Empires as well, and when he was made anew there the old one stayed in Xtreme Legends (reported on
// Discord: "in an ideal world, the base game edit mode would be entirely replaced with Empire Mode's functionality").
//
// Xtreme Legends' own OFFICER EDIT has all of it now (dw4ce_editor.cpp; when its files are missing it opens Empires' editor instead). BODYGUARD EDIT stays,
// Empires has none. What is made in one game is there in the other one:
//
//   An officer of Xtreme Legends has 64 bytes (0x464578 + 64 * number): what he begins with (24, as at 0x463FA8 for everybody: +0 whether he is there,
//   life, Musou, attack, defence, weapon), his record (24, the one every officer has: +3 voice, +4 body, +5 colours, +6 moves, +8 attack and defence,
//   +0x0A what else he can do, +0x15 weapon), his four parts, his name. Moves are the number of a character, whoever it is: his own editor offered few.
//   One of Empires has 24 bytes (0x4D7520 + 24 * number), which Empires itself unpacks to such a record (0x1FD370) and packs from one of Xtreme Legends
//   (0x1FCFA0); from_xl does the latter here, to_xl the way back. Bodies: 42 and 43 are the man and the woman of Xtreme Legends, 42 to 47 the six of
//   Empires, of which the first and the fourth are those two. All six are in Xtreme Legends too (dw4ce_figures.cpp).
//
// Which one counts: the last one made. A game's own save may be older than what the other game has saved since. So a file beside the memory card has
// both forms of all four, and what each game wrote to the card last: when a game takes from the card just what it wrote, and the file has somebody
// newer, he takes that place.

#include "dw4ce.hpp"
#include "dw4ce_empires.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>

namespace dw4ce::edited {

using namespace ps2;

namespace {

constexpr std::uint32_t kPeople = 4, kFirstNumber = 42;

// Xtreme Legends
constexpr std::uint32_t kSlots = 0x464578, kSlot = 64, kGained = 0x463FA8, kXtremeGained = 0x4658A0, kGain = 24, kPaintName = 0x138C60, kRecords = 0x362678, kRecordCount = 0x36267C, kRecord = 24;
constexpr std::uint32_t kInputCode = 0x629F40, kMenu = 0x36A2F0 - 0x710C;
#define ENTER_EDT(address) address##u
// Empires
constexpr std::uint32_t kEmpSlots = 0x4D7520, kEmpSlot = 24, kUnpack = 0x1FD370, kRegister = 0x13E230, kTypes = 0x37EF90, kTypeSize = 18;
constexpr std::uint32_t kEditMode = 7, kMenuMode = 1, kLeave = 0x13;
constexpr std::uint32_t kCameForThis = 0x3E20100;  // our own word: the editor was opened from Xtreme Legends (in memory, so that a saved state has it too)

using Xl = std::array<std::uint8_t, kSlot>;
using Emp = std::array<std::uint8_t, kEmpSlot>;

bool used(const Xl &x) { return x[0] != 0; }
bool used(const Emp &e) { return e[0x0F] >> 1 & 1; }

struct Person {
    std::uint8_t known = 0;                // somebody, or that there is nobody, is known at all
    std::uint8_t apart = 0;                // both games have somebody of their own here, from before they shared them, and no other place was free
    std::uint8_t wrote_xl = 0, wrote_emp = 0;
    Xl xl{}, on_card_xl{};
    Emp emp{}, on_card_emp{};
};
struct File {
    char mark[4] = {'D', 'W', '4', 'E'};
    std::uint32_t version = 1;
    std::array<Person, kPeople> people;
} g;
bool g_read = false;

bool g_from_card = false;   // Xtreme Legends has taken a save
bool g_xl_begins = false;   // it goes on after Empires
bool g_emp_from_card = false, g_emp_begins = false;
bool g_wanted = false;      // Empires' menu shall open the editor
std::array<Emp, kPeople> g_seen{};
bool g_seen_any = false;

std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".edited"; }

void read_file() {
    if (g_read) return;
    g_read = true;
    std::FILE *f = path().empty() ? nullptr : os::open(path(), "rb");
    if (!f) return;
    File other;
    if (std::fread(&other, sizeof other, 1, f) == 1 && !std::memcmp(other.mark, g.mark, 4) && other.version == g.version) g = other;
    std::fclose(f);
}

void write_file() {
    std::string why;
    if (!path().empty() && !os::replace_file(path(), &g, sizeof g, &why)) std::fprintf(stderr, "[edited] %s\n", why.c_str());
}

template <typename T> T from(std::uint32_t at) {
    T t;
    for (std::uint32_t i = 0; i < t.size(); ++i) t[i] = ld8(at + i);
    return t;
}
template <typename T> void put(std::uint32_t at, const T &t) {
    for (std::uint32_t i = 0; i < t.size(); ++i) st8(at + i, t[i]);
}
std::uint16_t half(const Emp &e, int at) { return static_cast<std::uint16_t>(e[at] | e[at + 1] << 8); }

// ---------------------------------------------------------------- the two forms

struct Type { std::uint8_t life, musou, attack, defence, rest[7]; };
// Normal, Berserker, Defender, Advisor, Warrior, Crusader, Average: Empires' table at 0x37EF90. Every one of the 42 characters has the same life and
// Musou in both games and in Xtreme Legends four fifths of the attack and the defence, so these are too
constexpr Type kTypeValues[8] = {
    {150, 150, 51, 49, {0x4B, 0x4B, 0x4B, 0x4B, 0x78, 0x50, 0x91}}, {135, 165, 58, 42, {0x52, 0x44, 0x52, 0x44, 0x64, 0x46, 0x82}},
    {165, 135, 45, 55, {0x4B, 0x50, 0x41, 0x50, 0x6E, 0x4B, 0x82}}, {150, 180, 47, 52, {0x36, 0x60, 0x38, 0x5E, 0x82, 0x50, 0x8C}},
    {140, 140, 43, 44, {0x3C, 0x5A, 0x46, 0x50, 0xB4, 0x82, 0x50}}, {180, 160, 60, 52, {0x5A, 0x5F, 0x50, 0x23, 0x50, 0x5A, 0x50}},
    {120, 150, 42, 44, {0x32, 0x41, 0x5A, 0x50, 0x82, 0x50, 0x82}}, {150, 150, 51, 49, {0x4B, 0x4B, 0x4B, 0x4B, 0x78, 0x50, 0x91}}};

// Whose weapon belongs to these moves: a character's own, or one of the plain ones, as Xtreme Legends' own editor gives them
std::uint8_t weapon_for(std::uint32_t moves) {
    if (moves < kFirstNumber) return static_cast<std::uint8_t>(moves);
    return moves == 0x2A || moves == 0x2B ? static_cast<std::uint8_t>(moves) : moves == 0x33 ? 0x2D : moves == 0x35 ? 0x2E : 0x2C;
}

// Behind the name three bytes are free: the figure (dw4ce_figures.cpp), the voice, and the type with the skill, each with 0x80, so that 0 is nothing known
void mark(Xl &x, const Emp &e) {
    const std::uint16_t h = half(e, 0x0E);
    x[0x3D] = static_cast<std::uint8_t>(0x80 | (h & 7)), x[0x3E] = static_cast<std::uint8_t>(0x80 | (h >> 3 & 7)), x[0x3F] = static_cast<std::uint8_t>(0x80 | (h >> 6 & 7) | (e[0x13] >> 4) << 3);
}

Xl to_xl(const Emp &e, std::uint32_t number) {
    Xl x{};
    const std::uint16_t h = half(e, 0x0E);
    const bool woman = (h & 7) >= 3;
    const std::uint8_t moves = static_cast<std::uint8_t>(h >> 10), weapon = weapon_for(moves);
    const Type &t = kTypeValues[used(e) ? h >> 6 & 7 : 0];
    const std::uint8_t gain[kGain] = {static_cast<std::uint8_t>(used(e)), t.life, t.musou, t.attack, t.defence, weapon, 4, 0x2E, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0, 0, 0, 0, 0, 0, 1, 0};
    std::memcpy(x.data(), gain, sizeof gain);
    std::uint8_t *r = x.data() + 0x18;
    r[0] = static_cast<std::uint8_t>(0x60 + number), r[1] = 1;  // his name is number 0x160 and following
    r[3] = (h >> 3 & 7) >= 3 ? 0x2B : 0x2A;
    r[4] = woman ? 0x2B : 0x2A;
    r[5] = e[0x0D] & 15, r[6] = used(e) ? moves : 0x2F;
    r[8] = t.attack, r[9] = t.defence;
    std::memcpy(r + 0x0A, t.rest, sizeof t.rest);
    r[0x11] = 0x10, r[0x14] = 0x40, r[0x15] = weapon, r[0x16] = 0xCE;
    if (used(e)) {
        std::memcpy(x.data() + 0x30, e.data() + 9, 4);
        for (int i = 0; i < 8 && e[i]; ++i) x[0x34 + i] = e[i];
        mark(x, e);
    }
    return x;
}

// What Empires does with somebody from an Xtreme Legends save (0x1FCFA0)
Emp from_xl(const Xl &x) {
    Emp e{};
    if (!used(x)) return e;
    for (int i = 0; i < 8 && x[0x34 + i]; ++i) e[i] = x[0x34 + i];
    std::memcpy(e.data() + 9, x.data() + 0x30, 4);
    e[0x0D] = static_cast<std::uint8_t>((x[0x1D] & 15) | (x[0x1F] & 15) << 4);
    const auto known = [&x](int at, std::uint32_t otherwise) { return x[static_cast<std::size_t>(at)] & 0x80 ? x[static_cast<std::size_t>(at)] & 7u : otherwise; };
    const std::uint32_t figure = known(0x3D, x[0x1C] == 0x2A ? 0 : 3), h = figure | known(0x3E, figure) << 3 | known(0x3F, 0) << 6 | 1u << 9 | (x[0x1E] & 63u) << 10;
    e[0x0E] = static_cast<std::uint8_t>(h), e[0x0F] = static_cast<std::uint8_t>(h >> 8);
    e[0x10] = 0x41, e[0x11] = 0xB1, e[0x12] = 0x54, e[0x13] = static_cast<std::uint8_t>((x[0x2A] & 15) | (x[0x3F] & 0x80 ? (x[0x3F] >> 3 & 15) << 4 : 0));
    e[0x14] = x[0x1A] & 3, e[0x15] = x[0x2F] & 15;
    return e;
}

}  // namespace

void write_made(std::uint32_t at, std::uint32_t slot, const Made &m) {
    Emp e{};
    for (std::uint32_t i = 0; i < 8 && ld8(at + 0x34 + i); ++i) e[i] = ld8(at + 0x34 + i);
    for (std::uint32_t i = 0; i < 4; ++i) e[9 + i] = static_cast<std::uint8_t>(m.parts[i]);
    const std::uint32_t h = m.figure | m.voice << 3 | m.type << 6 | 1u << 9 | m.moves << 10;
    e[0x0D] = static_cast<std::uint8_t>(m.colour), e[0x0E] = static_cast<std::uint8_t>(h), e[0x0F] = static_cast<std::uint8_t>(h >> 8), e[0x13] = static_cast<std::uint8_t>(m.skill << 4);
    put(at, to_xl(e, slot));
}

namespace {

// The same person: name, parts, colours, figure, voice, type and moves. The rest says how far he has come
bool same(const Emp &a, const Emp &b) {
    return used(a) == used(b) && !std::strncmp(reinterpret_cast<const char *>(a.data()), reinterpret_cast<const char *>(b.data()), 9) && !std::memcmp(a.data() + 9, b.data() + 9, 4) &&
           (a[0x0D] & 15) == (b[0x0D] & 15) && half(a, 0x0E) == half(b, 0x0E) && a[0x13] >> 4 == b[0x13] >> 4;
}

void made_in_xl(Person &p, const Xl &x) { p.known = 1, p.apart = 0, p.xl = x, p.emp = from_xl(x); }
void made_in_empires(std::uint32_t i, const Emp &e) {
    Person &p = g.people[i];
    if (!p.known || p.apart || !same(p.emp, e)) p.xl = to_xl(e, i);
    p.known = 1, p.apart = 0, p.emp = e;
}

// ---------------------------------------------------------------- in Xtreme Legends

// He takes his place there. Like the game when its editor saves (0x2001F0) and when it takes a save (0x13AB70)
void enter_xl(Cpu &c, std::uint32_t i) {
    const Xl &x = g.people[i].xl, was = from<Xl>(kSlots + i * kSlot);
    const bool goes_on = used(x) && used(was) && was[0x1E] == x[0x1E] && !std::memcmp(was.data() + 0x34, x.data() + 0x34, 9);  // the same man in other clothes keeps what he has gained
    put(kSlots + i * kSlot, x);
    for (const std::uint32_t table : {kGained, kXtremeGained}) {
        const std::uint32_t at = table + (kFirstNumber + i) * kGain;
        if (!goes_on || !ld8(at))
            for (std::uint32_t k = 0; k < kGain; ++k) st8(at + k, x[k]);
    }
    if (const std::uint32_t records = ld32(kRecords), count = ld32(kRecordCount); records && count > 8 && count < 0x400)
        for (std::uint32_t k = 0; k < kRecord; ++k) st8(records + (count - 8 + i) * kRecord + k, x[0x18 + k]);
    Guest w(c);
    w.arg(0, 0x160 + i), w.call(kPaintName);  // the picture of the name
}

void xl_now(Cpu &c) {
    if (!g_from_card && !g_xl_begins) return;
    read_file();
    for (Person &p : g.people)  // from a build in which the four other figures were the man and the woman here
        if (p.known && !p.apart && used(p.emp) && used(p.xl) && !(p.xl[0x3D] & 0x80)) mark(p.xl, p.emp);
    for (std::uint32_t i = 0; i < kPeople; ++i) {
        Person &p = g.people[i];
        const Xl x = from<Xl>(kSlots + i * kSlot);
        if (p.known && p.xl == x) continue;
        const bool older = p.known && !p.apart && (g_xl_begins || (p.wrote_xl ? x == p.on_card_xl : !used(x)));
        if (older) {
            enter_xl(c, i);
            std::fprintf(stderr, "[edited] officer %u of Empires is in Xtreme Legends now: %.8s\n", i + 1, reinterpret_cast<const char *>(p.xl.data() + 0x34));
        } else if (!g_xl_begins) {
            if (p.apart) p.xl = x;
            else made_in_xl(p, x);
        }
    }
    g_from_card = g_xl_begins = false;
}

// ---------------------------------------------------------------- in Empires

void enter_empires(Cpu &c, std::uint32_t i) {
    put(kEmpSlots + i * kEmpSlot, g.people[i].emp);
    if (used(g.people[i].emp)) {
        Guest w(c);
        w.arg(0, i), w.arg(1, w.scratch), w.call(kUnpack);
        w.arg(0, i), w.arg(1, w.scratch), w.call(kRegister);
    }
    std::fprintf(stderr, "[edited] officer %u of Xtreme Legends is in Empires now: %.8s\n", i + 1, reinterpret_cast<const char *>(g.people[i].emp.data()));
}

void look() {
    for (std::uint32_t i = 0; i < kPeople; ++i) g_seen[i] = from<Emp>(kEmpSlots + i * kEmpSlot);
    g_seen_any = true;
}

// In the menu, and before Empires writes to the card
void empires_now(Cpu &c) {
    read_file();
    if (g_emp_from_card || g_emp_begins || !g_seen_any) {
        for (std::uint32_t i = 0; i < kPeople; ++i) {
            Person &p = g.people[i];
            const Emp e = from<Emp>(kEmpSlots + i * kEmpSlot);
            if (p.known && p.emp == e) continue;
            if (!p.known) {
                if (used(e)) made_in_empires(i, e);
            } else if (p.apart) {
                p.emp = e;
            } else if (same(p.emp, e)) {
                p.emp = e;  // he has come farther
            } else if (!used(e) || (p.wrote_emp && e == p.on_card_emp) || (g_emp_begins && !g_emp_from_card)) {
                enter_empires(c, i);
            } else if (p.wrote_emp || !used(p.xl)) {
                made_in_empires(i, e);  // from a save this file does not know
            } else {
                // They meet for the first time, and each game has somebody of its own in this place. Empires' stays, the other one goes where nobody is
                std::uint32_t to = 0;
                while (to < kPeople && (used(g.people[to].xl) || used(from<Emp>(kEmpSlots + to * kEmpSlot)))) ++to;
                if (to == kPeople) {
                    p.apart = 1, p.emp = e;
                    continue;
                }
                Xl moved = p.xl;
                moved[0x18] = static_cast<std::uint8_t>(0x60 + to);
                made_in_xl(g.people[to], moved);
                enter_empires(c, to);
                p.known = 0, made_in_empires(i, e);
            }
        }
        g_emp_from_card = g_emp_begins = false;
        look();
        return;
    }
    for (std::uint32_t i = 0; i < kPeople; ++i) {
        const Emp e = from<Emp>(kEmpSlots + i * kEmpSlot);
        if (e == g_seen[i]) continue;
        made_in_empires(i, e);
        std::fprintf(stderr, "[edited] Empires' editor made officer %u: %.8s\n", i + 1, reinterpret_cast<const char *>(e.data()));
    }
    look();
}

}  // namespace

void starts(bool empires) {
    if (empires) g_emp_begins = true, g_seen_any = false;
    else g_xl_begins = g_read;  // (not at the very beginning: there the save comes first)
}

void forget() { g_seen_any = false; }  // (also when a program goes on that waited)

// 0x1F5140: the main menu begins
void main_menu(Cpu &c) {
    if (complete_edition() && has_empires()) xl_now(c);
}

// 0x629EF4 in the editor's overlay: an entry of the first menu was chosen and has glowed, the page would be left now. For OFFICER EDIT it stays as it is,
// and Empires starts
std::uint32_t entry_chosen(Cpu &) {
    if (!complete_edition() || !has_empires() || ld32(kInputCode) != 0x27BDFFE0u) return 0;
    if (editor::on()) return 0;        // it is all in Xtreme Legends' own editor (dw4ce_editor.cpp)
    const std::uint32_t menu = ld32(kMenu);
    if (ld32(menu + 0x760) || chosen().original) return 0;  // BODYGUARD EDIT, or the game as it was
    st32(menu + 0x76C, 0);             // one can choose again
    g_wanted = true, start_empires();
    return ENTER_EDT(0x629F30);
}

void taken_xl() { g_from_card = true; }
void written_xl(Cpu &c) {  // the game packs its data for the card
    if (!complete_edition()) return;
    if (has_empires()) xl_now(c);
    read_file();
    for (std::uint32_t i = 0; i < kPeople; ++i) {
        Person &p = g.people[i];
        const Xl x = from<Xl>(kSlots + i * kSlot);
        if (!p.known || p.xl != x) p.apart ? void(p.xl = x) : made_in_xl(p, x);
        p.on_card_xl = x, p.wrote_xl = 1;
    }
    write_file();
}

// 0x13AFF0, 0x13B140, 0x13B2B0: Empires takes a save
std::uint32_t taken_empires(Cpu &) { return g_emp_from_card = true, 0; }

// 0x13B490: it packs its data for the card; a0 what for. The parts of a campaign (5, 7) and the options alone (9) have no edited officers
std::uint32_t written_empires(Cpu &c) {
    if (!complete_edition() || c.r[4].w[0] == 5 || c.r[4].w[0] == 7 || c.r[4].w[0] == 9) return 0;
    empires_now(c);
    for (std::uint32_t i = 0; i < kPeople; ++i) g.people[i].on_card_emp = from<Emp>(kEmpSlots + i * kEmpSlot), g.people[i].wrote_emp = 1;
    write_file();
    return 0;
}

// Every frame of Empires' first menu: true when it shall be left for the editor (s1 the mode)
bool opens_editor(Cpu &c) {
    if (!complete_edition()) return false;
    empires_now(c);
    if (!g_wanted) return false;
    g_wanted = false;
    st32(kCameForThis, 1);
    c.r[17].sd[0] = kEditMode;
    return true;
}

// 0x12E104 in the main loop: mode s3 begins. After the editor it would be the menu, but who came for the editor goes back
std::uint32_t mode_begins(Cpu &c) {
    if (!complete_edition() || c.r[19].w[0] != kMenuMode || ld32(kCameForThis) != 1) return 0;
    st32(kCameForThis, 0);
    empires_now(c);
    start_xl();
    return 0;
}

}  // namespace dw4ce::edited
