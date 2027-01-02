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
// both forms of them, and what each game wrote to the card last: when a game takes from the card just what it wrote, and the file has somebody
// newer, he takes that place.
//
// That file is a shelf with room for 52. Each game still has four places, in its memory and in its save, and knows which files of the shelf are in them.
// The pages of SELECT FILE, and the list of the edited officers on the select screen, put others into the places; whoever leaves one goes back to the
// shelf with all he has gained.
//
// A file has its fixed place on the pages: SELECT FILE begins with the four of a page (middle_asked), whoever was fetched into one of the places for a
// battle. And what a save keeps of somebody is only the number of his place, so the file goes with it: with a battle saved in the middle and with the
// stories of Musou Mode in a byte of the player's that the game leaves alone, with the Xtreme mode where dw4ce_officers.cpp has its officer. When it goes on
// he is brought back to that place, and it is he whom SELECT FILE keeps from being changed, on every page. (Until 1.8.1 the pages showed whoever stood in the
// places, and CONTINUE went on with somebody else.)

#include "dw4ce_dw5.hpp"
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
#include <vector>

namespace dw4ce::edited {

using namespace ps2;

namespace {

constexpr std::uint32_t kFirstNumber = 42;

// Xtreme Legends
constexpr std::uint32_t kSlots = 0x464578, kSlot = 64, kGained = 0x463FA8, kXtremeGained = 0x4658A0, kGain = 24, kPaintName = 0x138C60, kRecords = 0x362678, kRecordCount = 0x36267C, kRecord = 24;
constexpr std::uint32_t kInputCode = 0x629F40, kMenu = 0x36A2F0 - 0x710C;
#define ENTER_EDT(address) address##u
// Empires
constexpr std::uint32_t kEmpSlots = 0x4D7520, kEmpSlot = 24, kUnpack = 0x1FD370, kRegister = 0x13E230, kTypes = 0x37EF90, kTypeSize = 18;
constexpr std::uint32_t kEditMode = 7, kMenuMode = 1, kLeave = 0x13;
// Which file is in each of the four places, behind a mark: in the games' memory, so that a saved state has it too. Without the mark they are the first four
struct Places { std::uint32_t mark, at; };
constexpr Places kInXl{0x7E00018, 0x7E0001C}, kInEmpires{0x3E20104, 0x3E20108};
constexpr std::uint32_t kPlacesMark = 0x43504C50;
constexpr std::uint32_t kPageAt = 0x7E0009C;     // which page SELECT FILE of Xtreme Legends was left at
constexpr std::uint32_t kFilePage = 0x36A2F0 - 0x7138;  // the pointer to what that page notes
// Who plays, in eight bytes a player of which the game uses six: in the settings it goes by, in the battle that was saved in the middle, in the eight stories
constexpr std::uint32_t kLivePlayers = 0x46EEA8, kMiddle = 0x465FA0, kMiddlePlayers = 0x466130, kStories = 0x464D20, kStorySize = 0x198, kFileOf = 7, kFileKnown = 0x80, kRecordKnown = 0x40;
constexpr std::uint32_t kXtremeRuns = 0x465D68, kXtremeNumber = 0x465D69, kSlotsInSave = 0x688;
constexpr std::uint32_t kCameForThis = 0x3E20100;  // our own word: the editor was opened from Xtreme Legends (in memory, so that a saved state has it too)

using Xl = std::array<std::uint8_t, kSlot>;
using Emp = std::array<std::uint8_t, kEmpSlot>;

constexpr std::size_t kNumber = 0x18;  // in an officer of Xtreme Legends: 0x60 + his place. On the shelf 0x60

bool used(const Xl &x) { return x[0] != 0; }
bool used(const Emp &e) { return e[0x0F] >> 1 & 1; }

Emp from_xl(const Xl &x);
Xl to_xl(const Emp &e, std::uint32_t number);
void remake_shelf();

struct Person {
    std::uint8_t known = 0;                // somebody, or that there is nobody, is known at all
    std::uint8_t apart = 0;                // both games have somebody of their own here, from before they shared them, and no other place was free
    std::uint8_t wrote_xl = 0, wrote_emp = 0;
    Xl xl{}, on_card_xl{};
    Emp emp{}, on_card_emp{};
};
struct OldFile {  // up to 1.2: the four, both games had the same
    char mark[4];
    std::uint32_t version;
    std::array<Person, kPlaces> people;
};
using Gained = std::array<std::uint8_t, kGain>;
struct Kept : Person {
    Gained gained{}, xtreme{};  // in Xtreme Legends, while he is not in one of its places
};
using Files = std::array<std::uint8_t, kPlaces>;
struct File {
    char mark[4] = {'D', 'W', '4', 'E'};
    std::uint32_t version = 2;
    Files in_xl{0, 1, 2, 3}, in_empires{0, 1, 2, 3};
    std::array<Kept, kShelf> people;
} g;
bool g_read = false;

bool g_from_card = false;   // Xtreme Legends has taken a save
bool g_xl_begins = false;   // it goes on after Empires
bool g_emp_from_card = false, g_emp_begins = false;
bool g_wanted = false;      // Empires' menu shall open the editor
std::array<Emp, kPlaces> g_seen{};
bool g_seen_any = false;
bool g_state_loaded = false;  // a saved state may be older than the shelf

std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".edited"; }

std::uint32_t nobody_there() {
    std::uint32_t i = 0;
    while (i < kShelf && g.people[i].known && (used(g.people[i].xl) || used(g.people[i].emp))) ++i;
    return i;
}

void read_file() {
    if (g_read) return;
    g_read = true;
    struct Then { ~Then() { remake_shelf(); } } then;
    std::FILE *f = path().empty() ? nullptr : os::open(path(), "rb");
    if (!f) return;
    std::vector<std::uint8_t> all(sizeof(File) + 1);
    all.resize(std::fread(all.data(), 1, all.size(), f));
    std::fclose(f);
    std::uint32_t version = 0;
    if (all.size() < 8 || std::memcmp(all.data(), g.mark, 4)) return;
    std::memcpy(&version, all.data() + 4, 4);
    if (version == g.version && all.size() == sizeof(File)) {
        std::memcpy(static_cast<void *>(&g), all.data(), sizeof g);
        for (Files *files : {&g.in_xl, &g.in_empires})
            for (std::uint8_t &file : *files) file %= kShelf;
    } else if (version == 1 && all.size() == sizeof(OldFile)) {
        OldFile old;
        std::memcpy(static_cast<void *>(&old), all.data(), sizeof old);
        for (std::uint32_t i = 0; i < kPlaces; ++i) {
            static_cast<Person &>(g.people[i]) = old.people[i];
            for (Xl *x : {&g.people[i].xl, &g.people[i].on_card_xl}) (*x)[kNumber] = 0x60;
        }
        for (std::uint32_t i = 0; i < kPlaces; ++i) {  // each game had somebody of its own here: now there is room for both
            Kept &p = g.people[i];
            const std::uint32_t to = p.apart ? nobody_there() : kShelf;
            if (to == kShelf) continue;
            Kept &moved = g.people[to];
            moved = p, moved.apart = 0, moved.wrote_emp = 0, moved.emp = from_xl(p.xl), moved.on_card_emp = {};
            p.apart = 0, p.wrote_xl = 0, p.xl = to_xl(p.emp, 0), p.on_card_xl = {};
            g.in_xl[i] = static_cast<std::uint8_t>(to);
        }
        std::fprintf(stderr, "[edited] the four officers of the older version are on the shelf now\n");
    }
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

// What he begins with and how fast he is goes by his weapon in Xtreme Legends: its editor has a table for that and knows no types. The moves of a character bring
// what that character has. (Until 1.10 Empires' types were used here too: a Crusader ran at 80, the slowest of all, also with the Rapier, the fastest weapon with
// 135. In Empires he still has his type and his skill, 0x3F keeps them.)
struct Begins { std::uint8_t life, musou, attack, defence, items, run, guard, jump; };
#include "dw4ce_begins.inc"
const Begins &by_weapon(std::uint32_t moves, bool woman, std::uint32_t of_19 = 0) {
    static constexpr std::uint8_t kMadeAfter[19] = {0, 1, 11, 14, 5, 16, 37, 30, 13, 19, 10, 18, 29, 25, 6, 26, 15, 2, 21};  // whom mods/build_sw1.py makes each of the 19 after: he runs as that one does
    if (of_19 - 1 < 19) return kOfCharacters[kMadeAfter[of_19 - 1]];
    if (moves < 42) return kOfCharacters[moves];
    for (const OfEditor &e : kOfEditor)
        if (e.moves == moves) return e.begins[woman];
    return kOfEditor[2].begins[woman];  // the plain sword
}

// Whose weapon belongs to these moves: a character's own, or one of the plain ones, as Xtreme Legends' own editor gives them
std::uint8_t weapon_for(std::uint32_t moves) {
    if (moves < kFirstNumber) return static_cast<std::uint8_t>(moves);
    return moves == 0x2A || moves == 0x2B ? static_cast<std::uint8_t>(moves) : moves == 0x33 ? 0x2D : moves == 0x35 ? 0x2E : 0x2C;
}

// Behind the name three bytes are free: the figure (dw4ce_figures.cpp), the voice, and the type with the skill, each with 0x80, so that 0 is nothing known
// The voice: Empires has three bits for its six. The officers' six (6 to 11 here) are in a byte of its form that the game leaves alone, with the nearest of
// its own in those bits for its editor.
constexpr int kMoreVoice = 0x17;
// Whose weapon of the 19 of Samurai Warriors he has, 1 to 19, 0 none: a byte of each form that the games leave alone. What the games read is one of the plain weapons instead, so without that
// disc, in an older version and wherever the computer plays him he is an officer like any other, and with the disc he has it again
constexpr std::size_t kOf19 = 0x17;
constexpr int kOf19InEmpires = 0x16;
constexpr std::uint8_t kPlainSword = 0x2F, kPlainSpear = 0x33, kPlainPike = 0x35;
constexpr std::uint8_t kPlainOf19[19] = {kPlainSpear, kPlainPike,  kPlainSword, kPlainSword, kPlainPike,  kPlainSword, kPlainSword, kPlainSpear, kPlainSword, kPlainSpear,
                                         kPlainSword, kPlainSword, kPlainSword, kPlainSword, kPlainSword, kPlainSpear, kPlainSword, kPlainPike,  kPlainSpear};
// In the same byte: he is the man or the woman of Xtreme Legends' own editor (6 and 7 there). For Empires he is the hero or the princess, the nearest it has.
constexpr std::uint8_t kOwnFigure = 0x40;
std::uint32_t near_figure(std::uint32_t figure) { return figure < 6 ? figure : figure == 6 ? 0 : 3; }
std::uint32_t voice_of(const Emp &e) { return e[kMoreVoice] & 0x80 ? e[kMoreVoice] & 15u : half(e, 0x0E) >> 3 & 7u; }

void mark(Xl &x, const Emp &e) {
    const std::uint16_t h = half(e, 0x0E);
    const int figure = h & 7;
    x[0x3D] = static_cast<std::uint8_t>(0x80 | (e[kMoreVoice] & kOwnFigure && figure % 3 == 0 ? 6 + figure / 3 : figure)), x[0x3E] = static_cast<std::uint8_t>(0x80 | voice_of(e)), x[0x3F] = static_cast<std::uint8_t>(0x80 | (h >> 6 & 7) | (e[0x13] >> 4) << 3);
}

std::uint32_t near_voice(std::uint32_t voice, std::uint32_t figure) { return voice <= 5 ? voice : figure < 3 ? 0 : 3; }

Xl to_xl(const Emp &e, std::uint32_t number) {
    Xl x{};
    const std::uint16_t h = half(e, 0x0E);
    const bool woman = (h & 7) >= 3;
    const std::uint8_t moves = static_cast<std::uint8_t>(h >> 10), weapon = weapon_for(moves);
    const Begins &t = by_weapon(used(e) ? moves : 0x2F, woman, used(e) ? e[kOf19InEmpires] : 0);
    const std::uint8_t gain[kGain] = {static_cast<std::uint8_t>(used(e)), t.life, t.musou, t.attack, t.defence, weapon, t.items, 0x2E, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0x29, 0, 0, 0, 0, 0, 0, 1, 0};
    std::memcpy(x.data(), gain, sizeof gain);
    std::uint8_t *r = x.data() + 0x18;
    r[0] = static_cast<std::uint8_t>(0x60 + number), r[1] = 1;  // his name is number 0x160 and following
    r[3] = (h >> 3 & 7) >= 3 ? 0x2B : 0x2A;
    r[4] = woman ? 0x2B : 0x2A;
    r[5] = e[0x0D] & 15, r[6] = used(e) ? moves : 0x2F;
    r[8] = t.attack, r[9] = t.defence, r[0x0A] = r[0x0B] = r[0x0C] = r[0x0D] = 0x4B;
    r[0x0E] = t.run, r[0x0F] = t.guard, r[0x10] = t.jump;
    r[0x11] = 0x10, r[0x14] = 0x40, r[0x15] = weapon, r[0x16] = 0xCE;
    if (used(e)) {
        std::memcpy(x.data() + 0x30, e.data() + 9, 4);
        for (int i = 0; i < 8 && e[i]; ++i) x[0x34 + i] = e[i];
        x[kOf19] = e[kOf19InEmpires];
        mark(x, e);
    }
    return x;
}

// Somebody made up to 1.10 has the values of a type: the same man with those of his weapon
Xl remade(Xl x) {
    if (!used(x)) return x;
    std::uint8_t *r = x.data() + 0x18;
    const Begins &t = by_weapon(r[6], r[4] == 0x2B, x[kOf19]);
    x[1] = t.life, x[2] = t.musou, x[3] = t.attack, x[4] = t.defence, x[6] = t.items;
    r[8] = t.attack, r[9] = t.defence, r[0x0A] = r[0x0B] = r[0x0C] = r[0x0D] = 0x4B, r[0x0E] = t.run, r[0x0F] = t.guard, r[0x10] = t.jump;
    return x;
}

// What Empires does with somebody from an Xtreme Legends save (0x1FCFA0)
Emp from_xl(const Xl &x) {
    Emp e{};
    if (!used(x)) return e;
    for (int i = 0; i < 8 && x[0x34 + i]; ++i) e[i] = x[0x34 + i];
    std::memcpy(e.data() + 9, x.data() + 0x30, 4);
    e[0x0D] = static_cast<std::uint8_t>((x[0x1D] & 15) | (x[0x1F] & 15) << 4);
    const auto known = [&x](int at, std::uint32_t otherwise, std::uint32_t bits = 7) { return x[static_cast<std::size_t>(at)] & 0x80 ? x[static_cast<std::size_t>(at)] & bits : otherwise; };
    const std::uint32_t shown = known(0x3D, x[0x1C] == 0x2A ? 6 : 7), figure = near_figure(shown), voice = known(0x3E, figure, 15);
    const std::uint32_t h = figure | near_voice(voice, figure) << 3 | known(0x3F, 0) << 6 | 1u << 9 | (x[0x1E] & 63u) << 10;
    e[0x0E] = static_cast<std::uint8_t>(h), e[0x0F] = static_cast<std::uint8_t>(h >> 8);
    e[0x10] = 0x41, e[0x11] = 0xB1, e[0x12] = 0x54, e[0x13] = static_cast<std::uint8_t>((x[0x2A] & 15) | (x[0x3F] & 0x80 ? (x[0x3F] >> 3 & 15) << 4 : 0));
    e[0x14] = x[0x1A] & 3, e[0x15] = x[0x2F] & 15;
    e[kOf19InEmpires] = x[kOf19];
    if (voice > 5) e[kMoreVoice] = static_cast<std::uint8_t>(0x80 | voice);
    if (shown > 5) e[kMoreVoice] |= kOwnFigure;
    return e;
}

}  // namespace

void write_made(std::uint32_t at, std::uint32_t slot, const Made &m) {
    Emp e{};
    for (std::uint32_t i = 0; i < 8 && ld8(at + 0x34 + i); ++i) e[i] = ld8(at + 0x34 + i);
    for (std::uint32_t i = 0; i < 4; ++i) e[9 + i] = static_cast<std::uint8_t>(m.parts[i]);
    const std::uint32_t of_19 = m.moves - kMovesOf19 < 19 ? m.moves - kMovesOf19 + 1 : 0, moves = of_19 ? kPlainOf19[of_19 - 1] : m.moves;
    const std::uint32_t figure = near_figure(m.figure), h = figure | near_voice(m.voice, figure) << 3 | m.type << 6 | 1u << 9 | moves << 10;
    e[kOf19InEmpires] = static_cast<std::uint8_t>(of_19);
    e[0x0D] = static_cast<std::uint8_t>(m.colour), e[0x0E] = static_cast<std::uint8_t>(h), e[0x0F] = static_cast<std::uint8_t>(h >> 8), e[0x13] = static_cast<std::uint8_t>(m.skill << 4);
    if (m.voice > 5) e[kMoreVoice] = static_cast<std::uint8_t>(0x80 | m.voice);
    if (m.figure > 5) e[kMoreVoice] |= kOwnFigure;
    put(at, to_xl(e, slot));
}

std::uint32_t moves_of(std::uint32_t slot) {
    const std::uint32_t at = kSlots + (slot & 3) * kSlot, of_19 = ld8(at + kOf19);
    return ld8(at) && of_19 - 1 < 19 ? kMovesOf19 + of_19 - 1 : ld8(at + 0x1E);
}
std::uint32_t of_19_in_empires(std::uint32_t at) { return ld8(at + kOf19InEmpires) <= 19 ? ld8(at + kOf19InEmpires) : 0; }
void mark_in_empires(std::uint32_t at, std::uint32_t of_19) { st8(at + kOf19InEmpires, static_cast<std::uint8_t>(of_19)); }
std::uint32_t plain_of_19(std::uint32_t which) { return kPlainOf19[std::min(which, 18u)]; }
std::uint32_t weapon_of_19(std::uint32_t number) {
    if (running() != Game::Xl || !complete_edition() || number - kFirstNumber >= kPlaces) return 0;
    const std::uint32_t moves = moves_of(number - kFirstNumber), kind = dw5::kFirstKind + moves - kMovesOf19;
    return moves >= kMovesOf19 && dw5::samurai_kind(kind) ? kind : 0;
}

namespace {

// The same person: name, parts, colours, figure, voice, type and moves. The rest says how far he has come
bool same(const Emp &a, const Emp &b) {
    return used(a) == used(b) && !std::strncmp(reinterpret_cast<const char *>(a.data()), reinterpret_cast<const char *>(b.data()), 9) && !std::memcmp(a.data() + 9, b.data() + 9, 4) &&
           (a[0x0D] & 15) == (b[0x0D] & 15) && half(a, 0x0E) == half(b, 0x0E) && voice_of(a) == voice_of(b) && a[0x13] >> 4 == b[0x13] >> 4 && a[kOf19InEmpires] == b[kOf19InEmpires] && (a[kMoreVoice] & kOwnFigure) == (b[kMoreVoice] & kOwnFigure);
}

std::uint32_t file_in(const Places &places, std::uint32_t i) { return ld32(places.mark) == kPlacesMark ? ld8(places.at + i) % kShelf : i; }
void set_files(const Places &places, const Files &files) {
    st32(places.mark, kPlacesMark);
    for (std::uint32_t i = 0; i < kPlaces; ++i) st8(places.at + i, files[i]);
}
Files files_in(const Places &places) {
    Files files;
    for (std::uint32_t i = 0; i < kPlaces; ++i) files[i] = static_cast<std::uint8_t>(file_in(places, i));
    return files;
}

// A save was taken: whose files are the four in it? Those that were in the places last, unless somebody else is there now, from an older save or another
// card; he is looked for on the shelf, and gets a file of his own when he is not on it. `is` says whether a file is his
template <typename Form, typename Is> Files found(const Files &last, const std::array<Form, kPlaces> &now, Is &&is) {
    Files out = last;
    std::array<bool, kShelf> taken{};
    for (std::uint32_t i = 0; i < kPlaces; ++i) {
        const Kept &p = g.people[last[i]];
        const bool his = !used(now[i]) || !p.known || !(used(p.xl) || used(p.emp)) || is(p, now[i]);
        std::uint32_t to = his && !taken[last[i]] ? last[i] : kShelf;
        for (std::uint32_t f = 0; f < kShelf && to == kShelf && used(now[i]); ++f)
            if (!taken[f] && g.people[f].known && is(g.people[f], now[i])) to = f;
        for (std::uint32_t f = 0; f < kShelf && to == kShelf; ++f)
            if (!taken[f] && std::find(last.begin(), last.end(), f) == last.end() && !(g.people[f].known && (used(g.people[f].xl) || used(g.people[f].emp)))) to = f;
        for (std::uint32_t f = 0; f < kShelf && to == kShelf; ++f)
            if (!taken[f]) to = f;
        out[i] = static_cast<std::uint8_t>(to), taken[to] = true;
    }
    return out;
}

// He was opened in an editor again and is `is` now: he keeps what he has gained. In 24 bytes stand life, Musou, attack and defence at 1 to 4 (another weapon
// begins with others: what he has added to them stays, up to the most the game allows, 0x13CEE0 to 0x13D000, and who has reached that keeps it), at 5 and from
// 16 on his weapon and what he knows of it, at 6 how many items he can carry (his rank adds to that), at 7 his orb and at 8 to 15 the items. Other moves have another
// weapon, which he takes up new and with it the number of items; what is beyond that he puts down. With the same weapon nobody loses a place for one.
Gained carried(const Xl &was, const Xl &is, const Gained &had) {
    static constexpr int kMost[5] = {0, 0xF0, 0xF0, 0x96, 0xD2};
    Gained out;
    std::copy_n(is.begin(), out.size(), out.begin());
    if (!used(was) || !used(is) || !had[0]) return out;
    for (std::size_t i = 1; i < 5; ++i) out[i] = was[i] == is[i] || had[i] >= kMost[i] ? had[i] : static_cast<std::uint8_t>(std::clamp(had[i] - was[i] + is[i], 1, kMost[i]));
    if (was[0x1E] == is[0x1E] && was[kOf19] == is[kOf19]) {
        std::copy(had.begin() + 5, had.end(), out.begin() + 5);
        out[6] = std::max(had[6], is[6]);
        return out;
    }
    constexpr std::uint8_t kNoItem = 0x29;
    out[7] = had[7];
    for (std::size_t i = 8; i < 16; ++i) out[i] = i < 8u + is[6] ? had[i] : kNoItem;
    return out;
}

// The same for everybody on the shelf, once it is read
void remake_shelf() {
    for (Kept &p : g.people) {
        const Xl is = remade(p.xl);
        if (!p.known || is == p.xl) continue;
        p.gained = carried(p.xl, is, p.gained), p.xtreme = carried(p.xl, is, p.xtreme), p.xl = is;
    }
}

void made_in_xl(Person &p, const Xl &x) { p.known = 1, p.apart = 0, p.xl = x, p.emp = from_xl(x); }
void made_in_empires(Kept &p, const Emp &e) {
    if (!p.known || !same(p.emp, e)) {
        const Xl was = p.xl;
        const bool again = p.known && used(was) && used(e) && !std::memcmp(p.emp.data(), e.data(), 8);  // the name says that it is he
        p.xl = to_xl(e, 0);
        p.gained = again ? carried(was, p.xl, p.gained) : Gained{}, p.xtreme = again ? carried(was, p.xl, p.xtreme) : Gained{};
    }
    p.known = 1, p.apart = 0, p.emp = e;
}

// ---------------------------------------------------------------- in Xtreme Legends

bool is_in_xl(const Kept &p, const Xl &x) { return p.xl == x || (p.wrote_xl && p.on_card_xl == x) || same(p.emp, from_xl(x)); }
Xl in_place(std::uint32_t i) {
    Xl x = from<Xl>(kSlots + i * kSlot);
    x[kNumber] = 0x60;
    return x;
}

// Who stands in the places of a loaded state may not be who is in those files by now
void look_again_xl() {
    if (!g_state_loaded) return;
    g_state_loaded = false;
    read_file();
    std::array<Xl, kPlaces> now;
    for (std::uint32_t i = 0; i < kPlaces; ++i) now[i] = in_place(i);
    set_files(kInXl, found(files_in(kInXl), now, is_in_xl));
}

void put_record(std::uint32_t i, const Xl &x) {  // the table of all officers has the four too
    if (const std::uint32_t records = ld32(kRecords), count = ld32(kRecordCount); records && count > 8 && count < 0x400)
        for (std::uint32_t k = 0; k < kRecord; ++k) st8(records + (count - 8 + i) * kRecord + k, x[0x18 + k]);
}

// The four from a save of 1.10 or before
void remake_places() {
    for (std::uint32_t i = 0; i < kPlaces; ++i) {
        const Xl was = from<Xl>(kSlots + i * kSlot), is = remade(was);
        if (is == was) continue;
        for (const std::uint32_t table : {kGained, kXtremeGained}) {
            const std::uint32_t at = table + (kFirstNumber + i) * kGain;
            put(at, carried(was, is, from<Gained>(at)));
        }
        put(kSlots + i * kSlot, is), put_record(i, is);
        std::fprintf(stderr, "[edited] officer %u has the values of his weapon now: %.8s\n", i + 1, reinterpret_cast<const char *>(is.data() + 0x34));
    }
}

// He takes his place there. Like the game when its editor saves (0x2001F0) and when it takes a save (0x13AB70). `other`: somebody else was there
void enter_xl(Cpu &c, std::uint32_t i, bool other) {
    const Kept &p = g.people[file_in(kInXl, i)];
    Xl x = p.known && used(p.xl) ? p.xl : to_xl(Emp{}, i);
    x[kNumber] = static_cast<std::uint8_t>(0x60 + i);
    const Xl was = from<Xl>(kSlots + i * kSlot);
    const bool again = !other && used(x) && used(was) && !std::memcmp(was.data() + 0x34, x.data() + 0x34, 9);  // the same man, changed in Empires
    put(kSlots + i * kSlot, x);
    for (const std::uint32_t table : {kGained, kXtremeGained}) {
        const std::uint32_t at = table + (kFirstNumber + i) * kGain;
        const Gained &his = table == kGained ? p.gained : p.xtreme;
        put(at, other && used(p.xl) && his[0] ? his : carried(again ? was : Xl{}, x, from<Gained>(at)));
    }
    put_record(i, x);
    Guest w(c);
    w.arg(0, 0x160 + i), w.call(kPaintName);  // the picture of the name
}

// Whoever is in this place, as he is now, goes on the shelf. An empty place takes nobody away from it: a new game has four of those
void stow_xl(std::uint32_t i) {
    const Xl x = in_place(i);
    if (!used(x)) return;
    Kept &p = g.people[file_in(kInXl, i)];
    if (!p.known || p.xl != x) made_in_xl(p, x);
    p.gained = from<Gained>(kGained + (kFirstNumber + i) * kGain), p.xtreme = from<Gained>(kXtremeGained + (kFirstNumber + i) * kGain);
}

void xl_now(Cpu &c) {
    if (!g_from_card && !g_xl_begins) return;
    read_file();
    for (Person &p : g.people)  // from a build in which the four other figures were the man and the woman here
        if (p.known && used(p.emp) && used(p.xl) && !(p.xl[0x3D] & 0x80)) mark(p.xl, p.emp);
    for (std::uint32_t i = 0; i < kPlaces; ++i) {
        const std::uint32_t file = file_in(kInXl, i);
        Kept &p = g.people[file];
        const Xl x = in_place(i);
        if (p.known && p.xl == x) continue;
        const bool older = p.known && (g_xl_begins || (p.wrote_xl ? x == p.on_card_xl : !used(x)));
        if (older) {
            enter_xl(c, i, false);
            std::fprintf(stderr, "[edited] file %u is in Xtreme Legends now, as officer %u: %.8s\n", file + 1, i + 1, reinterpret_cast<const char *>(p.xl.data() + 0x34));
        } else if (!g_xl_begins) {
            made_in_xl(p, x);
        }
    }
    g_from_card = g_xl_begins = false;
}

// Whom does a number that was kept mean? note: the file, when it is known
bool means(std::uint32_t number, std::uint32_t note, std::uint32_t place) {
    if (number - kFirstNumber >= kPlaces) return false;
    return note & kFileKnown ? (note & 0x7F) == file_in(kInXl, place) : number - kFirstNumber == place;
}

void bring_xl(Cpu &c, const Files &files) {
    read_file(), look_again_xl();
    const Files before = files_in(kInXl);
    if (files == before) return;
    for (std::uint32_t i = 0; i < kPlaces; ++i) stow_xl(i);
    set_files(kInXl, files);
    for (std::uint32_t i = 0; i < kPlaces; ++i)
        if (files[i] != before[i]) enter_xl(c, i, true);
}

// ---------------------------------------------------------------- in Empires

void enter_empires(Cpu &c, std::uint32_t i) {
    const std::uint32_t file = file_in(kInEmpires, i);
    const Kept &p = g.people[file];
    put(kEmpSlots + i * kEmpSlot, p.known ? p.emp : Emp{});
    if (used(p.emp)) {
        Guest w(c);
        w.arg(0, i), w.arg(1, w.scratch), w.call(kUnpack);
        w.arg(0, i), w.arg(1, w.scratch), w.call(kRegister);
    }
    std::fprintf(stderr, "[edited] file %u is in Empires now, as officer %u: %.8s\n", file + 1, i + 1, reinterpret_cast<const char *>(p.emp.data()));
}

void look() {
    for (std::uint32_t i = 0; i < kPlaces; ++i) g_seen[i] = from<Emp>(kEmpSlots + i * kEmpSlot);
    g_seen_any = true;
}

// In the menu, and before Empires writes to the card
void empires_now(Cpu &c) {
    read_file();
    if (g_emp_from_card || g_emp_begins || !g_seen_any) {
        std::array<Emp, kPlaces> now;
        for (std::uint32_t i = 0; i < kPlaces; ++i) now[i] = from<Emp>(kEmpSlots + i * kEmpSlot);
        if (g_emp_from_card || g_state_loaded || ld32(kInEmpires.mark) != kPlacesMark)
            set_files(kInEmpires, found(g_emp_from_card || ld32(kInEmpires.mark) != kPlacesMark ? g.in_empires : files_in(kInEmpires), now, [](const Kept &p, const Emp &e) { return p.emp == e || (p.wrote_emp && p.on_card_emp == e) || same(p.emp, e); }));
        for (std::uint32_t i = 0; i < kPlaces; ++i) {
            Kept &p = g.people[file_in(kInEmpires, i)];
            const Emp e = now[i];
            if (p.known && p.emp == e) continue;
            if (!p.known) {
                if (used(e)) made_in_empires(p, e);
            } else if (same(p.emp, e)) {
                p.emp = e;  // he has come farther
            } else if (!used(e) || (p.wrote_emp && e == p.on_card_emp) || (g_emp_begins && !g_emp_from_card)) {
                enter_empires(c, i);
            } else {
                made_in_empires(p, e);  // from a save this file does not know
            }
        }
        g_emp_from_card = g_emp_begins = g_state_loaded = false;
        look();
        return;
    }
    for (std::uint32_t i = 0; i < kPlaces; ++i) {
        Emp e = from<Emp>(kEmpSlots + i * kEmpSlot);
        if (e == g_seen[i]) continue;
        if (e[kMoreVoice] & 0x80 && (half(e, 0x0E) >> 3 & 7) != (half(g_seen[i], 0x0E) >> 3 & 7)) e[kMoreVoice] = 0, put(kEmpSlots + i * kEmpSlot, e);  // another voice was chosen there
        const std::uint32_t file = file_in(kInEmpires, i);
        made_in_empires(g.people[file], e);
        std::fprintf(stderr, "[edited] Empires' editor made officer %u, file %u: %.8s\n", i + 1, file + 1, reinterpret_cast<const char *>(e.data()));
    }
    look();
}

void bring_empires(Cpu &c, const Files &files) {
    empires_now(c);
    const Files before = files_in(kInEmpires);
    set_files(kInEmpires, files);
    for (std::uint32_t i = 0; i < kPlaces; ++i)
        if (files[i] != before[i]) enter_empires(c, i);
    look();
}

}  // namespace

void starts(bool empires) {
    if (empires) g_emp_begins = true, g_seen_any = false;
    else g_xl_begins = g_read;  // (not at the very beginning: there the save comes first)
}

void forget() { g_seen_any = false, g_state_loaded = true; }  // (also when a program goes on that waited)

// 0x1F5140: the main menu begins
void main_menu(Cpu &c) {
    if (!complete_edition()) return;
    remake_places();
    if (has_empires()) xl_now(c);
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

// ---------------------------------------------------------------- the shelf, for the pages and the list

std::uint32_t file_at(std::uint32_t place) { return file_in(running() == Game::Empires ? kInEmpires : kInXl, place & 3); }

std::string name_on_shelf(std::uint32_t file) {
    read_file();
    const Kept &p = g.people[file % kShelf];
    for (std::uint32_t i = 0; i < kPlaces; ++i)  // who is in a place may have been made anew since
        if (running() != Game::Empires && file_in(kInXl, i) == file) {
            const Xl x = in_place(i);
            return used(x) ? std::string(reinterpret_cast<const char *>(x.data() + 0x34), strnlen(reinterpret_cast<const char *>(x.data() + 0x34), 8)) : std::string{};
        }
    return p.known && used(p.xl) ? std::string(reinterpret_cast<const char *>(p.xl.data() + 0x34), strnlen(reinterpret_cast<const char *>(p.xl.data() + 0x34), 8)) : std::string{};
}

std::string name_in(std::uint32_t place) {
    const Xl x = in_place(place & 3);
    return used(x) ? std::string(reinterpret_cast<const char *>(x.data() + 0x34), strnlen(reinterpret_cast<const char *>(x.data() + 0x34), 8)) : std::string{};
}

std::array<std::uint8_t, 64> person(std::uint32_t file) {
    read_file();
    for (std::uint32_t i = 0; i < kPlaces; ++i)
        if (running() != Game::Empires && file_in(kInXl, i) == file) return in_place(i);
    return g.people[file % kShelf].xl;
}

// Who plays a story of Musou Mode that is on the card: 0x80 and his file, 0 when it is none of these or not known
std::uint32_t in_story(std::uint32_t story) {
    const std::uint32_t at = kStories + (story & 7) * kStorySize, note = ld8(at + kFileOf);
    return complete_edition() && ld8(at) - kFirstNumber < kPlaces && note & kFileKnown && (note & 0x7F) < kShelf && on_shelf(note & 0x7F) ? note : 0;
}

bool on_shelf(std::uint32_t file) {
    read_file();
    for (std::uint32_t i = 0; i < kPlaces; ++i)
        if (running() != Game::Empires && file_in(kInXl, i) == file) return used(in_place(i));
    return g.people[file % kShelf].known && used(g.people[file % kShelf].xl);
}

// Is he who stands in this place in a battle that was saved in the middle, or does he play the Xtreme mode?
bool in_the_middle(std::uint32_t place) {
    if (!ld8(kMiddle)) return false;
    for (std::uint32_t at = kMiddlePlayers; at <= kMiddlePlayers + 8; at += 8)
        if (means(ld8(at), ld8(at + kFileOf), place)) return true;
    return false;
}
bool in_xtreme(std::uint32_t place) {
    return (ld8(kXtremeRuns) && means(ld8(kXtremeNumber), officers::xtreme_file(), place)) || xtreme::plays_elsewhere([place](std::uint32_t number, std::uint32_t note) { return means(number, note, place); });
}
// SELECT FILE notes it for its four rows when it begins, a bit each for those who may be changed. Another page has other people
void locks() {
    const std::uint32_t page = ld32(kFilePage);
    if (!page) return;
    std::uint32_t not_middle = 0, not_xtreme = 0;
    for (std::uint32_t i = 0; i < kPlaces; ++i) not_middle |= static_cast<std::uint32_t>(!in_the_middle(i)) << i, not_xtreme |= static_cast<std::uint32_t>(!in_xtreme(i)) << i;
    st8(page + 0x4931, static_cast<std::uint8_t>(not_middle)), st8(page + 0x4932, static_cast<std::uint8_t>(not_xtreme));
}

// The four of a page of SELECT FILE, `way` from the one before
void turn_page(Cpu &c, int way) {
    const bool empires = running() == Game::Empires;
    const std::uint32_t pages = kShelf / kPlaces, was = empires ? file_in(kInEmpires, 0) / kPlaces : ld32(kPageAt) % pages, page = (was + pages + static_cast<std::uint32_t>(way)) % pages;
    Files files;
    for (std::uint32_t i = 0; i < kPlaces; ++i) files[i] = static_cast<std::uint8_t>(page * kPlaces + i);
    if (!empires) st32(kPageAt, page);
    empires ? bring_empires(c, files) : bring_xl(c, files);
    if (!empires) locks();
}

// Somebody who plays goes on: he has to stand in the place his number says
void bring_back(Cpu &c, std::uint32_t number, std::uint32_t note) {
    const std::uint32_t place = number - kFirstNumber, file = note & 0x7F;
    if (place >= kPlaces || !(note & kFileKnown) || file >= kShelf || file_in(kInXl, place) == file) return;
    Files files = files_in(kInXl);
    if (const auto at = std::find(files.begin(), files.end(), file); at != files.end()) *at = files[place];
    files[place] = static_cast<std::uint8_t>(file);
    std::fprintf(stderr, "[edited] file %u is officer %u again, who goes on\n", file + 1, place + 1);
    bring_xl(c, files);
}
void middle_goes_on(Cpu &c, std::uint32_t player, std::uint32_t number) { bring_back(c, number, ld8(kMiddlePlayers + player * 8 + kFileOf)); }
// Until 1.8.1 a story did not say which of the game's own officers plays it, and it went on with Zhao Yun, the first record; those stories still do
std::uint32_t officer_in_story(std::uint32_t story, std::uint32_t player) {
    const std::uint32_t at = kStories + (story & 7) * kStorySize + player * 8, note = ld8(at + kFileOf), record = (note & 0x3F) << 8 | ld8(at + kFileOf - 1);
    if (!complete_edition() || !officers::officer(ld8(at))) return kNobody;
    return note >> 6 == 1 && (record < ld32(kRecordCount) || dw5::is(record)) ? record : 0;
}
std::uint32_t story_goes_on(Cpu &c) {  // 0x149DE0: the settings of story a0 are taken
    const std::uint32_t story = c.r[4].w[0] & 7, at = kStories + story * kStorySize;
    if (!complete_edition()) return 0;
    for (std::uint32_t player = 0; player < 2; ++player) {
        bring_back(c, ld8(at + player * 8), ld8(at + player * 8 + kFileOf));
        if (const std::uint32_t record = officer_in_story(story, player); record != kNobody) officers::choose(player, record);
    }
    return 0;
}

// SELECT FILE asks for each of the four places whether he is in a battle that was saved in the middle (0x13B4A0), and whether he plays the Xtreme mode
// (0x13B450): then he stays as he is. Before the first question the four of a page are put there
std::uint32_t middle_asked(Cpu &c) {
    const std::uint32_t place = c.r[4].w[0];
    if (!complete_edition() || place >= kPlaces) return 0;
    if (!place) {
        if (!editor::on()) st32(kPageAt, 0);
        turn_page(c, 0);
    }
    c.r[2].sd[0] = in_the_middle(place);
    return c.r[31].w[0] | 1u;
}
std::uint32_t xtreme_asked(Cpu &c) {
    const std::uint32_t place = c.r[4].w[0];
    if (!complete_edition() || place >= kPlaces) return 0;
    c.r[2].sd[0] = in_xtreme(place);
    return c.r[31].w[0] | 1u;
}

// 0x2001F0 puts the 64 bytes at `from` into a place, and what somebody begins with into his gains, for the editor knows new officers only. This is somebody who
// was there and has been changed
void changed(std::uint32_t place, std::uint32_t from_) {
    const Xl was = in_place(place);
    Xl is = from<Xl>(from_);
    is[0] = 1, is[kNumber] = static_cast<std::uint8_t>(0x60 + place), is[kNumber + 1] = 1;
    for (const std::uint32_t table : {kGained, kXtremeGained}) {
        const std::uint32_t at = table + (kFirstNumber + place) * kGain;
        put(at, carried(was, is, from<Gained>(at)));
    }
    put(kSlots + place * kSlot, is);
}

// Somebody from the shelf, in this place of Xtreme Legends unless he is in one already: in which one he is
std::uint32_t bring(Cpu &c, std::uint32_t place, std::uint32_t file) {
    Files files = files_in(kInXl);
    if (const auto at = std::find(files.begin(), files.end(), file); at != files.end()) return static_cast<std::uint32_t>(at - files.begin());
    files[place & 3] = static_cast<std::uint8_t>(file);
    bring_xl(c, files);
    return place & 3;
}

// A save takes the place of the game's data now (from where it lies), or what was saved last does: whose files are the four in it?
void taken_xl(std::uint32_t save) {
    g_from_card = true, g_state_loaded = false;
    read_file();
    std::array<Xl, kPlaces> now;
    for (std::uint32_t i = 0; i < kPlaces; ++i) now[i] = from<Xl>(save + kSlotsInSave + i * kSlot), now[i][kNumber] = 0x60;
    set_files(kInXl, found(g.in_xl, now, is_in_xl));
}
void written_xl(Cpu &c) {  // the game packs its data for the card; a0 what for: 4 a story of Musou Mode, 7 a battle in the middle
    if (!complete_edition()) return;
    if (c.r[4].w[0] == 4 || c.r[4].w[0] == 7)
        for (std::uint32_t player = 0; player < 2; ++player) {
            const std::uint32_t at = kLivePlayers + player * 8, place = ld8(at) - kFirstNumber;
            const std::uint32_t record = officers::officer(ld8(at)) ? officers::record_of_player(ld8(at)) : 0;  // the game's own officers are 47 and 48, whoever it is
            st8(at + kFileOf - 1, static_cast<std::uint8_t>(record));
            st8(at + kFileOf, static_cast<std::uint8_t>(place < kPlaces ? kFileKnown | file_in(kInXl, place) : record ? kRecordKnown | record >> 8 : 0));
        }
    if (has_empires()) xl_now(c);
    read_file(), look_again_xl();
    for (std::uint32_t i = 0; i < kPlaces; ++i) {
        stow_xl(i);
        Kept &p = g.people[file_in(kInXl, i)];
        p.on_card_xl = in_place(i), p.wrote_xl = 1;
    }
    g.in_xl = files_in(kInXl);
    write_file();
}

// 0x13AFF0, 0x13B140, 0x13B2B0: Empires takes a save. 0x13B400: it leaves the editor or a mode and puts back the four that were saved last (up to 1.27 nobody noted that one, and they were
// taken for the editor's work: the four of the page that had been looked at were written over)
std::uint32_t taken_empires(Cpu &) { return g_emp_from_card = true, 0; }
// 0x13B128, the end of 0x13AFF0: when its editor called it, there was a save, or none after all. Its page stays, and what comes next is a change again (up to 1.27 the second save of a visit
// made another officer of the one that had been changed, in the first empty file)
std::uint32_t taken_back(Cpu &c) {
    const std::uint32_t back = ld32(c.r[29].w[0] + 0x10);  // ra lies on the stack
    if (!complete_edition() || ld32(0x6A8A00) != 0x27BDFF80u || back < 0x6AF570 || back >= 0x6AFA10) return 0;
    bring_empires(c, files_in(kInEmpires));
    return 0;
}

// 0x13B490: it packs its data for the card; a0 what for. The parts of a campaign (5, 7) and the options alone (9) have no edited officers
std::uint32_t written_empires(Cpu &c) {
    if (!complete_edition() || c.r[4].w[0] == 5 || c.r[4].w[0] == 7 || c.r[4].w[0] == 9) return 0;
    empires_now(c);
    for (std::uint32_t i = 0; i < kPlaces; ++i) {
        Kept &p = g.people[file_in(kInEmpires, i)];
        p.on_card_emp = from<Emp>(kEmpSlots + i * kEmpSlot), p.wrote_emp = 1;
    }
    g.in_empires = files_in(kInEmpires);
    write_file();
    return 0;
}

// 0x1FD3E4: Empires makes a record of its form (v0). a1: the voice
std::uint32_t voice_unpacked(Cpu &c) {
    if (const std::uint32_t v = ld8(c.r[2].w[0] + kMoreVoice); v & 0x80) c.r[5].d[0] = 44 + std::min((v & 15) - 6, 5u);
    return 0;
}

// 0x1FD4E8: the record (s0) is done. He has the moves and the weapon of one of the 19 if the byte says so and they are there
std::uint32_t unpacked_in_empires(Cpu &c) {
    constexpr std::uint32_t kStyle = 6, kWeapon = 0x16;
    const std::uint32_t k = ld8(c.r[2].w[0] + kOf19InEmpires) - 1u, to = c.r[16].w[0];
    if (complete_edition() && k < 19 && dw5::samurai_kind(dw5::kFirstKind + k)) st8(to + kStyle, static_cast<std::uint8_t>(dw5::kFirstMovesInEmpires + k)), st8(to + kWeapon, static_cast<std::uint8_t>(dw5::kFirstKind + k));
    return 0;
}
void arm_in_empires(std::uint32_t place, bool with) {
    const std::uint32_t at = kEmpSlots + place * kEmpSlot, k = ld8(at + kOf19InEmpires) - 1u;
    if (!used(from<Emp>(at)) || k >= 19 || !dw5::samurai_kind(dw5::kFirstKind + k)) return;
    if (with) return dw5::arm(kFirstNumber + place, k);
    const std::uint32_t record = ld32(0x3C80F4) + (kFirstNumber + place) * 26;
    st8(record + 6, kPlainOf19[k]), st8(record + 0x16, weapon_for(kPlainOf19[k]));
}

// 0x143F10, its editor asks what voice a0 is called: one of the officers' has its name from here
std::uint32_t voice_named(Cpu &c) {
    constexpr std::uint32_t kMade = 0x3C8C28, kPerson = 0x99C0, kText = 0x3E201E0;
    const std::uint32_t v = ld8(ld32(kMade) + kPerson + kMoreVoice);
    if (!complete_edition() || !(v & 0x80)) return 0;
    const std::string text = "Officer " + std::to_string((v & 15) - 5);
    for (std::uint32_t i = 0; i <= text.size(); ++i) st8(kText + i, static_cast<std::uint8_t>(text.c_str()[i]));
    c.r[2].sd[0] = kText;
    return c.r[31].w[0] | 1u;
}

// 0x6A8A20, SELECT FILE of its editor looks at the buttons: left and right turn over to other files of the shelf, and so do up and down at the ends. The
// page then goes on as for somebody who pressed down and came to this file: it loads the figure and the words.
void empires_help() {  // the help lines, without and with Delete: which files these are, and that there are more
    constexpr std::uint32_t kLines[2] = {0x37AEA4, 0x37AEF8}, kTexts = 0x3E20110, kTextSize = 0x60;
    const std::uint32_t first = file_in(kInEmpires, 0);
    const std::string files = "\x1bMFFiles " + std::to_string(first + 1) + "-" + std::to_string(first + kPlaces) + " of " + std::to_string(kShelf) + "  \x1bMGSelect  ";
    for (std::uint32_t i = 0; i < 2; ++i) {
        const std::string text = files + (i ? "\x1bMCDelete  " : "") + "\x1bMAEnter  \x1bMBBack";
        for (std::uint32_t k = 0; k <= text.size(); ++k) st8(kTexts + i * kTextSize + k, static_cast<std::uint8_t>(text.c_str()[k]));
        st32(kLines[i], kTexts + i * kTextSize);
    }
}
std::uint32_t empires_files(Cpu &c) {
    constexpr std::uint32_t kPage = 0x3C8C38, kRow = 0x4280, kPressed = 0x3C86E0, kRepeated = 0x3C86E4, kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80;
    if (!complete_edition() || chosen().original || ld32(0x6A8A00) != 0x27BDFF80u || ld32(0x6A8A20) != 0x8F828970u) return 0;
    const std::uint32_t row = ld32(kPage) + kRow, slot = ld8(row) & 3, moved = ld32(kRepeated);
    // A campaign has its own four officers in the save, and after one of those the places need not be the four of a page
    bool a_page = true;
    for (std::uint32_t i = 0; i < kPlaces; ++i) a_page &= file_in(kInEmpires, i) == file_in(kInEmpires, 0) / kPlaces * kPlaces + i;
    if (!a_page) {
        turn_page(c, 0), st8(row, static_cast<std::uint8_t>((slot + 3) & 3)), st32(kRepeated, kDown);
    } else if (!(ld32(kPressed) & 0x7000)) {
        if (moved & (kLeft | kRight)) turn_page(c, moved & kLeft ? -1 : 1), st8(row, static_cast<std::uint8_t>((slot + 3) & 3)), st32(kRepeated, kDown);
        else if ((slot == 0 && moved & kUp) || (slot == 3 && moved & kDown && !(moved & kUp))) turn_page(c, moved & kUp ? -1 : 1);
    }
    empires_help();
    empires_editor::offer();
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
    battle_is_over();
    if (c.r[19].w[0] == kEditMode) empires_editor::begins();
    if (complete_edition() && !chosen().original && c.r[19].w[0] == kEditMode) empires_help();  // before SELECT FILE sets its line for the first time
    if (!complete_edition() || c.r[19].w[0] != kMenuMode || ld32(kCameForThis) != 1) return 0;
    st32(kCameForThis, 0);
    empires_now(c);
    start_xl();
    return 0;
}

}  // namespace dw4ce::edited
