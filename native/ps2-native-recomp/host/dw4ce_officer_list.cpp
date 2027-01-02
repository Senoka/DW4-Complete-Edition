// SELECT OFFICER: the officers of a kingdom on the character select screen.
//
// Square on the select screen opens it for the kingdom that is chosen there. The page is the game's own SELECT MODEL (the one circle opens) with
// a list of names in place of the figures: its opening and closing, the 3D figure in the middle, turning it with L1/R1, the panel with the name
// and the values and the help line are all the game's code. The hooks here go in and out of its loop (overlay OVL_SEL.BIN, 0x623B50):
//
//   0x623C7C  the screen looks at the buttons: square goes the way circle goes
//   0x623F38  a figure is about to be loaded: ours
//   0x624018  the figure is being loaded: the list goes on moving
//   0x624314  the page looks at the buttons: ours instead; for another figure it goes back to where one is loaded
//   0x6246F4  the choice is written down: 47 or 48, with the officer behind it in dw4ce_officers.cpp
//   0x61FEF0  the figures of SELECT MODEL are drawn: the list instead
//
// Among the officers of no kingdom the ones made in OFFICER EDIT come first, all of them that are on the shelf (dw4ce_edited.cpp). The game has four places
// for those; whoever the list stands on is put into one of them, and who was there comes back when somebody else is chosen.
//
// Everything the page knows is in the game's memory, so it is part of a saved state.

#include "dw4ce.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_loot.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::officers {

using namespace ps2;
using namespace draw;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u;

// our own memory, behind that of dw4ce_officers.cpp
constexpr std::uint32_t kPage = 0x7E0B000;
constexpr std::uint32_t kState = kPage, kKingdom = kPage + 4, kRow = kPage + 8, kTop = kPage + 12, kCount = kPage + 16;
constexpr std::uint32_t kShown = kPage + 20;     // how the figure looks that is there or being loaded (look())
constexpr std::uint32_t kStill = kPage + 24;     // frames since the list last moved
constexpr std::uint32_t kStep = kPage + 28;      // how far the page is with leaving, or with its picture
constexpr std::uint32_t kAgain = kPage + 32;     // the figure is loaded again, the page itself is open
constexpr std::uint32_t kLeave = kPage + 36;     // triangle was pressed while the figure was being loaded
constexpr std::uint32_t kBattle = kPage + 40;    // the number of the battle that has been chosen, or none
constexpr std::uint32_t kPlaceFor = kPage + 44;  // for the edited officers: which of the four places, and from bit 8 on the file that was in it
constexpr std::uint32_t kEdited = 0x8000;        // in the list: a file of the shelf instead of a record
constexpr std::uint32_t kDressed = kPage + 0xF0, kDressedParts = kPage + 0xF4;  // 1: the figure there is put together from these parts
constexpr std::uint32_t kLast = kPage + 48;      // of each force, 0 to 8: the record chosen last
constexpr std::uint32_t kList = kPage + 0x100;   // the records, two bytes each
constexpr std::uint32_t kHere = kPage + 0x400;   // whether each of them fights in the coming battle, on the player's side; a byte each
constexpr std::uint32_t kHelp = kPage + 0x800;   // our help lines, 128 bytes each
constexpr std::uint32_t kTitle = kPage + 0xC00;  // what sends the title to video memory
constexpr std::uint32_t kPackets = kPage + 0x1000, kPacketRoom = 0x4000;
constexpr std::uint32_t kMainRows = kPage + 0xDF0, kMainAt = kPage + 0xDF4, kMainRow = kPage + 0xE00, kMainRowSize = 0x40;  // see main_rows()
enum State : std::uint32_t { kClosed, kLoading, kOpen, kLeaving };

// the game's
constexpr std::uint32_t kWork = 0x363108, kPressed = 0x362D18, kRepeated = 0x362D1C, kRecords = 0x362678, kNamePointers = 0x3345B0;
constexpr std::uint32_t kCharacters = 0x9220, kKind = 0x9230, kForces = 0x923C, kForceIds = 0x9240, kForce = 0x955C, kCostumes = 0x9540, kFigure = 0x9574, kDark = 0x9578;
constexpr std::uint32_t kInRow = 0x9250, kRowOf = 0x9260, kRowSize = 184, kPlace = 0x9560, kModel = 0x9570;  // how many a force has, who they are, which one is chosen; which of his looks
constexpr std::uint32_t kPictures = 0x7F60, kPictureSize = 0x140, kTitlePicture = 11;  // what sends its pictures; SELECT MODEL is number 11
constexpr std::uint32_t kWidget = 0x7F20, kWidgetFrame = 0x59E0 + 0x2548;              // of the page: 0 opening, 1 open, 2 closing, 4 closed; and since when
constexpr std::uint32_t kOfficerTitle = 0x05300080, kLetteringMark = 0x4D344544;       // build_menu.py's SELECT OFFICER
constexpr std::uint32_t kCross = 0x4000, kTriangle = 0x1000, kSquare = 0x8000, kLeft = 0x80, kRight = 0x20, kUp = 0x10, kDown = 0x40;

constexpr std::uint32_t kLoader = 0x362420;  // whose figure is loaded

constexpr std::uint32_t kBattles = 139;

constexpr int kRowsShown = 10, kRowHeight = 22, kFirstRow = 135, kNameX = 30, kBoxWidth = 0xC0, kBoxY = 0x80, kBoxHeight = 256;

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t work() { return ld32(kWork); }
bool here_now() { return ld32(0x623B50) == 0x27BDFEE0u && work(); }  // the overlay of the select screen is loaded
std::uint32_t record_at(std::uint32_t record) { return ld32(kRecords) + record * 24; }
std::uint32_t name_of(std::uint32_t record) { return ld16(record_at(record)); }
std::uint32_t at_row(std::uint32_t row) { return ld16(kList + row * 2); }
std::uint32_t chosen() { return at_row(ld32(kRow)); }

// Two officers with the same body, colours, moves and weapon are the same figure
std::uint32_t look(std::uint32_t record) {
    if (record & kEdited) return 0x80000000u | record;
    if (looks::Shown s; looks::shown_as(record, s)) return 0x40000000u | record;
    const std::uint32_t at = record_at(record);
    return ld8(at + 4) | ld8(at + 5) << 8 | ld8(at + 6) << 16 | ld8(at + 0x15) << 24;
}

std::string name_text(std::uint32_t name) {
    std::string s;
    for (std::uint32_t at = ld32(kNamePointers + name * 4); at && ld8(at) && s.size() < 32; ++at) s += static_cast<char>(ld8(at));
    return s;
}

// The names of those who lead a squad on the player's side in the battle that has been chosen, from its file on the disc: 0x120 + the number of the
// battle in the game's table of its files. Its first part has two lists for each side, the squads and the plans they follow, as dw4ce_officers.cpp knows them.
std::vector<bool> names_here() {
    std::vector<bool> out(286);
    if (ld32(kBattle) >= kBattles) return out;
    const std::uint32_t entry = 0x453320 + (0x120 + ld32(kBattle)) * 8, sector = ld32(entry), size = ld32(entry + 4);
    if (size < 0x40 || size > 0x200000) return out;
    std::vector<std::uint8_t> file((size + disc::kSector - 1) / disc::kSector * disc::kSector);
    if (!disc::read(sector, static_cast<std::uint32_t>(file.size() / disc::kSector), file.data())) return out;
    const auto word = [&](std::size_t at) {
        std::uint32_t v = 0;
        if (at + 4 <= file.size()) std::memcpy(&v, file.data() + at, 4);
        return v;
    };
    const std::uint32_t part = word(4), squads = part + word(part + 4), plans = part + word(part + 8);
    const std::uint32_t squad_count = word(squads), plan_count = word(plans);
    if (squad_count > 200 || plan_count > 255 || squads + 4 + squad_count * 16 > file.size() || plans + 4 + plan_count * 12 > file.size()) return out;
    for (std::uint32_t i = 0; i < squad_count; ++i) {
        const std::uint32_t plan = file[squads + 4 + i * 16];
        if (plan >= plan_count) continue;
        const std::uint32_t record = file[plans + 4 + plan * 12 + 2] | file[plans + 4 + plan * 12 + 3] << 8;
        if (record < ld32(kRecords + 4) - 8 && name_of(record) < out.size()) out[name_of(record)] = true;
    }
    return out;
}

// Which battle has been chosen. The menus that ask for one before the character keep it beside the place where they want the choice (s3); a battle that
// asks for another character has begun already. In Musou mode it is not known yet.
std::uint32_t battle_of(const Cpu &c) {
    const std::uint32_t result = c.r[19].w[0], kind = c.r[21].w[0];
    if (result < 0x100 || result >= 0x01FFFFC0u) return ~0u;
    if (ld32(result - 0x70) == 0x14D6C4) return ld8(0x46ECF6);
    return kind == 5 || kind == 6 || kind == 7 || kind == 16 ? ld32(result + 0x1C) : ~0u;
}

// The forces of the select screen: 0 Wei, 1 Wu, 2 Shu, 8 all the others. In Musou mode it is the story, and those of the others are 3 to 7: Dong Zhuo,
// Lu Bu, Yuan Shao, the Yellow Turbans, the Nanman. Then only their own people are in the list.
constexpr std::uint32_t kOthers = 8, kForceOf = 0x332FB0;  // kForceOf: a byte for each of the 42 characters
bool belongs(std::uint32_t record, std::uint32_t to) {
    const std::uint32_t of = force(record);
    return of == to || (to == kOthers && of >= 3 && of != kNoForce);
}

// The officers of a force, those who fight in the battle first and then the others, by name; without the one the other player has. Among all the others the
// force of the character who is chosen at the moment comes first
void fill(std::uint32_t wanted, std::uint32_t player, std::uint32_t character) {
    const std::uint32_t near = character < 42 ? ld8(kForceOf + character) : kNoForce;
    const std::uint32_t other = 1 - player;
    const std::uint32_t taken = ld32(work() + kCharacters + other * 4) == 47 + other ? name_of(chosen_by(other)) : ~0u;
    std::vector<std::pair<std::string, std::uint32_t>> all;
    std::vector<bool> seen(286);
    for (std::uint32_t record = 42; record < ld32(kRecords + 4) - 8; ++record) {
        if (!belongs(record, wanted)) continue;
        const std::uint32_t name = name_of(record);
        if (seen[name]) continue;
        seen[name] = true;
        if (name != taken) all.emplace_back(name_text(name), record);
    }
    const std::vector<bool> here = names_here();
    std::stable_sort(all.begin(), all.end(), [&](const auto &a, const auto &b) {
        const bool first = here[name_of(a.second)], second = here[name_of(b.second)];
        if (first != second) return first;
        const bool one = force(a.second) == near, other_one = force(b.second) == near;
        return one != other_one ? one : a.first < b.first;
    });
    std::uint32_t n = 0;
    st32(kKingdom, wanted), st32(kRow, 0);
    const auto add = [&](std::uint32_t entry, bool fights) {
        st16(kList + n * 2, static_cast<std::uint16_t>(entry)), st8(kHere + n, fights);
        if (entry == ld32(kLast + wanted * 4)) st32(kRow, n);
        ++n;
    };
    // the original has its four in the row of all the others, and in Musou mode (4) in that of every story
    if ((wanted == kOthers || ld32(work() + kKind) == 4) && !dw4ce::chosen().original) {
        const std::uint32_t theirs = ld32(work() + kCharacters + other * 4) - 42;  // the other player's place
        if (character - 42 < edited::kPlaces) st32(kLast + wanted * 4, kEdited | edited::file_at(character - 42));
        for (std::uint32_t file = 0; file < edited::kShelf; ++file)
            if (edited::on_shelf(file) && !(theirs < edited::kPlaces && edited::file_at(theirs) == file)) add(kEdited | file, false);
    }
    for (const auto &[text, record] : all) add(record, here[name_of(record)]);
    st32(kCount, n);
}

void keep_in_view() {
    const int count = static_cast<int>(ld32(kCount)), row = static_cast<int>(ld32(kRow));
    int top = static_cast<int>(ld32(kTop));
    top = std::clamp(top, row - kRowsShown + 1, row);
    st32(kTop, static_cast<std::uint32_t>(std::clamp(top, 0, std::max(0, count - kRowsShown))));
}

void sound(const Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(0x19A800);
}

// The panel shows the name and the values of this one
void show_values(const Cpu &c, std::uint32_t number) {
    Guest g(c);
    g.arg(0, number), g.call(0x621280);
}

// The place for whoever of the edited officers the list stands on: that of the one who is chosen on the screen, else one that is empty, else the last. Not
// the other player's
void find_place(std::uint32_t player, std::uint32_t character) {
    const std::uint32_t theirs = ld32(work() + kCharacters + (1 - player) * 4) - 42;
    std::uint32_t place = character - 42;
    if (place >= edited::kPlaces || place == theirs) {
        place = theirs == 3 ? 2 : 3;
        for (std::uint32_t i = edited::kPlaces; i-- > 0;)
            if (i != theirs && !edited::on_shelf(edited::file_at(i))) place = i;
    }
    st32(kPlaceFor, place | edited::file_at(place) << 8);
}
void put_back(Cpu &c) { edited::bring(c, ld32(kPlaceFor) & 3, ld32(kPlaceFor) >> 8); }

// The number the game knows somebody of the list by
std::uint32_t number_of(Cpu &c, std::uint32_t entry) { return entry & kEdited ? 42 + edited::bring(c, ld32(kPlaceFor) & 3, entry & 0xFF) : kEach + entry; }

// An edited officer is one of the six figures of Empires, or the old man or woman: his body is that one from now on
void figure_of_place(std::uint32_t place) { figures::show(ld8(0x464578 + place * 64 + 0x1C) == 0x2B, figures::of_slot(place)); }

// Up and down go through the list, left and right a page at a time
void move(Cpu &c, std::uint32_t player) {
    const std::uint32_t pads = ld32(kRepeated) >> player * 16;
    const int count = static_cast<int>(ld32(kCount)), row = static_cast<int>(ld32(kRow));
    int to = row;
    if (pads & kUp) to = row ? row - 1 : count - 1;
    else if (pads & kDown) to = row + 1 < count ? row + 1 : 0;
    else if (pads & kLeft) to = std::max(0, row - kRowsShown);
    else if (pads & kRight) to = std::min(count - 1, row + kRowsShown);
    if (pads & (kLeft | kRight)) st32(kTop, static_cast<std::uint32_t>(static_cast<int>(ld32(kTop)) + to - row));
    if (to == row) return void(st32(kStill, ld32(kStill) + 1));
    st32(kRow, static_cast<std::uint32_t>(to)), st32(kStill, 0);
    keep_in_view();
    st32(kLast + ld32(kKingdom) * 4, chosen());
    sound(c, 0);
    show_values(c, number_of(c, chosen()));
}

std::uint32_t character_shown(std::uint32_t stack) {  // the one of the 42 who is chosen on the select screen
    const std::uint32_t force = ld32(stack + 0x11C), place = ld32(stack + 0x118);
    return ld32(work() + 0x9260 + force * 184 + place * 4);
}

// ---------------------------------------------------------------- the characters of Dynasty Warriors 5 (dw4ce_dw5.cpp) are main characters: they stand in the game's own rows

constexpr std::uint32_t kWearsAnother = 2;  // in kAgain: one of them is loaded again with another look, the game's own page is open
std::uint32_t main_record(std::uint32_t number) { return number >= kEach && dw5::is(number - kEach) ? number - kEach : 0; }

// Behind the game's own in the row of their kingdom, as it is made for a player. There is room for the pictures of 17
void add_main(std::uint32_t player) {
    const std::uint32_t w = work(), other = 1 - player;
    const bool story = ld32(w + kKind) == 4;
    const auto chosen_is = [&](std::uint32_t who, std::uint32_t record) { return ld32(w + kCharacters + who * 4) == 47 + who && chosen_by(who) == record; };
    for (std::uint32_t record = dw5::kRecord; record < dw5::kRecord + dw5::kOfDw5; ++record) {
        if (!dw5::is(record) || chosen_is(other, record)) continue;
        const auto his = [&](std::uint32_t id) { return belongs(record, id) || (story && id >= 3 && force(record) == kOthers); };  // who has no kingdom may play every story of the others
        std::uint32_t rows = ld32(w + kForces), row = 0;
        while (row < rows && !his(ld32(w + kForceIds + row * 4))) ++row;
        if (row == rows && !story && rows < 4) st32(w + kForceIds + row * 4, force(record)), st32(w + kInRow + row * 4, 0), st32(w + kForces, ++rows);
        const std::uint32_t place = row < rows ? ld32(w + kInRow + row * 4) : 17;
        if (place >= 17) continue;
        st32(w + kRowOf + row * kRowSize + place * 4, kEach + record), st32(w + kInRow + row * 4, place + 1);
        if (chosen_is(player, record)) st32(w + kForce, row), st32(w + kPlace + row * 4, place);
    }
}

// The characters of Samurai Warriors have a row of their own behind the others. The game's work area has room for four rows, with seventeen people in each, and all four are taken in
// most modes; so all rows are kept here, and the game's four are those around the one that is shown: whenever the wheel with the kingdoms turns, the row it turns to is
// written into the place it turns to. Of more than seventeen people the strip shows a part, which moves with whoever is chosen.
// A row of ours: its id, how many, who is chosen, the first one of the strip; then the characters, two bytes each
constexpr std::uint32_t kStrip = 17, kStripPortraits = 0x3414, kMostInRow = 28;
std::uint32_t main_row(std::uint32_t row) { return kMainRow + row * kMainRowSize; }
bool samurai_row(std::uint32_t row) { return ld32(kMainRows) && row + 1 == ld32(kMainRows); }
void show_strip(std::uint32_t row, std::uint32_t place) {  // the people of a row, in one of the game's four
    const std::uint32_t w = work(), at = main_row(row), n = std::min<std::uint32_t>(ld16(at + 2), kStrip);
    for (std::uint32_t i = 0; i < n; ++i) st32(w + kRowOf + place * kRowSize + i * 4, ld16(at + 8 + (ld16(at + 6) + i) * 2));
    st32(w + kInRow + place * 4, n), st32(w + kPlace + place * 4, ld16(at + 4) - ld16(at + 6));
}
// The kingdoms before and behind it: the wheel shows two of each, and with four places the second one is the same on both sides; it is only seen on the side it comes from
void show_kingdoms(std::uint32_t row, std::uint32_t place, int way) {
    const int rows = static_cast<int>(ld32(kMainRows)), places = static_cast<int>(ld32(work() + kForces));
    for (const int d : {2 * way, 1, -1, 0}) st32(work() + kForceIds + static_cast<std::uint32_t>((static_cast<int>(place) + d + places * 2) % places) * 4, ld16(main_row(static_cast<std::uint32_t>((static_cast<int>(row) + d + rows * 2) % rows))));
}
void main_rows(std::uint32_t player) {
    const std::uint32_t w = work(), other = 1 - player, rows = ld32(w + kForces);
    st32(kMainRows, 0);
    std::vector<std::uint32_t> people;
    std::uint32_t chosen = ~0u;
    for (std::uint32_t record = dw5::kRecord + dw5::kOfDw5; record < dw5::kRecord + dw5::kMen; ++record) {
        if (!dw5::is(record) || (ld32(w + kCharacters + other * 4) == 47 + other && chosen_by(other) == record)) continue;
        if (ld32(w + kCharacters + player * 4) == 47 + player && chosen_by(player) == record) chosen = static_cast<std::uint32_t>(people.size());
        people.push_back(kEach + record);
    }
    if (people.empty() || rows > 4) return;
    for (std::uint32_t row = 0; row < rows; ++row) {
        const std::uint32_t at = main_row(row), n = std::min(ld32(w + kInRow + row * 4), kMostInRow);
        st16(at, static_cast<std::uint16_t>(ld32(w + kForceIds + row * 4))), st16(at + 2, static_cast<std::uint16_t>(n)), st16(at + 4, static_cast<std::uint16_t>(ld32(w + kPlace + row * 4))), st16(at + 6, 0);
        for (std::uint32_t i = 0; i < n; ++i) st16(at + 8 + i * 2, static_cast<std::uint16_t>(ld32(w + kRowOf + row * kRowSize + i * 4)));
    }
    const std::uint32_t at = main_row(rows), place = chosen == ~0u ? 0 : chosen, picture = ld16(main_row(0)) == 7 ? 6 : 7;  // of a kingdom that is in no row now: one of the stories
    st16(at, static_cast<std::uint16_t>(picture)), st16(at + 2, static_cast<std::uint16_t>(people.size())), st16(at + 4, static_cast<std::uint16_t>(place)), st16(at + 6, static_cast<std::uint16_t>(place < kStrip ? 0 : place - kStrip + 1));
    for (std::size_t i = 0; i < people.size(); ++i) st16(at + 8 + static_cast<std::uint32_t>(i) * 2, static_cast<std::uint16_t>(people[i]));
    st32(kMainRows, rows + 1), st32(w + kForces, std::min(rows + 1, 4u));
    if (const std::uint32_t art = dw5::row_picture()) {
        const std::uint32_t sends = w + kPictures + (picture + 2) * kPictureSize;
        st32(sends + 0x120, art), st32(sends + 0x130, art + 0x4800);
    }
    const std::uint32_t row = chosen != ~0u ? rows : std::min(ld32(w + kForce), rows - 1);
    st32(kMainAt, row), st32(w + kForce, row % 4);
    show_strip(row, row % 4), show_kingdoms(row, row % 4, 1);
}
// Left and right at an end of the strip: it moves on, and the game goes from the place beside the end to the end
void move_strip(Cpu &c, std::uint32_t player) {
    const std::uint32_t row = ld32(kMainAt), at = main_row(row), pads = ld32(kRepeated) >> player * 16, stack = c.r[29].w[0], place = ld32(stack + 0x118);
    if (!ld32(kMainRows) || ld16(at + 2) <= kStrip || !(pads & (kLeft | kRight)) || ld32(kPressed) >> player * 16 & (kCross | kTriangle | kSquare | 0x2000)) return;
    const std::uint32_t last = ld16(at + 2) - kStrip;
    std::uint32_t first = ld16(at + 6);
    if (pads & kLeft && place == 0) {
        if (first) --first, st32(stack + 0x118, 1);
        else first = last;
    } else if (!(pads & kLeft) && place == kStrip - 1) {
        if (first < last) ++first, st32(stack + 0x118, kStrip - 2);
        else first = 0;
    } else return;
    st16(at + 6, static_cast<std::uint16_t>(first));
    const std::uint32_t w = work(), was = ld32(w + kPlace + row % 4 * 4), in = ld32(stack + 0x11C);
    show_strip(row, in), st32(w + kPlace + in * 4, was);
    for (std::uint32_t i = 0; i < kStrip; ++i) {
        Guest g(c);
        g.arg(0, ld32(w + kRowOf + in * kRowSize + i * 4));
        st32(w + kStripPortraits + i * 4, g.call(0x13D2B0));
    }
}

// Left and right on SELECT MODEL: the game has all looks of its own characters loaded, theirs are loaded when they are wanted
std::uint32_t main_input(Cpu &c, std::uint32_t player) {
    const std::uint32_t number = character_shown(c.r[29].w[0]), pads = ld32(kRepeated) >> player * 16;
    const std::uint32_t looks = main_record(number) ? dw5::looks(main_record(number)) : 0;
    if (!looks) return 0;
    if (ld32(kPressed) >> player * 16 & (kCross | kTriangle)) return st32(kAgain, 0), 0;
    if (!(pads & (kLeft | kRight))) return 0;
    const std::uint32_t look = (c.r[18].w[0] + (pads & kLeft ? looks - 1 : 1)) % looks;
    sound(c, 0);
    Guest g(c);
    g.arg(0, look), g.call(0x6206E0);
    st32(work() + kModel, look), st32(kAgain, kWearsAnother);
    set(c.r[18], look), set(c.r[21], number), set(c.r[16], work());
    return ENTER(0x623F18);
}

}  // namespace

// ---------------------------------------------------------------- the loop of the select screen. s4: the player, s1: its work area

std::uint32_t row_turns(Cpu &c) {  // 0x624B20: a0 where the row stands, a2 1 to the next one, else back
    if (!here_now() || !ld32(kMainRows)) return 0;
    const std::uint32_t rows = ld32(kMainRows), places = ld32(work() + kForces), row = ld32(kMainAt), place = ld32(c.r[4].w[0]), step = c.r[6].w[0] == 1 ? 1 : 0;
    const std::uint32_t to = (row + (step ? 1 : rows - 1)) % rows, there = (place + (step ? 1 : places - 1)) % places, at = main_row(row);
    st16(at + 4, static_cast<std::uint16_t>(ld32(work() + kPlace + place * 4) + ld16(at + 6)));
    show_kingdoms(row, place, step ? 1 : -1), show_strip(to, there), st32(kMainAt, to);
    return 0;
}

std::uint32_t select_begins(Cpu &c) {  // 0x623B50
    unique::now();
    if (here_now()) st32(kState, kClosed), st32(kAgain, 0), st32(kBattle, battle_of(c));
    return 0;
}

// The lists of the screen are filled (a player's: s0): one who already is an officer finds his kingdom chosen
std::uint32_t lists_made(Cpu &c) {  // 0x623A18
    if (!here_now()) return 0;
    const std::uint32_t player = c.r[16].w[0] & 1, w = work();
    add_main(player);
    if (ld32(w + kCharacters + player * 4) == 47 + player && !dw5::is(chosen_by(player))) {
        const std::uint32_t record = chosen_by(player);
        for (std::uint32_t i = 0; i < ld32(w + kForces) && i < 4; ++i)
            if (const std::uint32_t id = ld32(w + kForceIds + i * 4); id <= kOthers && belongs(record, id)) st32(w + kForce, i), st32(kLast + id * 4, record);
    }
    main_rows(player);
    return 0;
}

std::uint32_t select_input(Cpu &c) {  // 0x623C7C
    const std::uint32_t player = c.r[20].w[0] & 1;
    if (!here_now()) return 0;
    if (ld32(kState) != kClosed && ld32(work() + kWidget) == 4) st32(kState, kClosed);
    if (ld32(kState) == kClosed) move_strip(c, player);
    if (!(ld32(kPressed) >> player * 16 & kSquare)) return 0;
    const std::uint32_t kingdom = !samurai_row(ld32(kMainAt)) ? ld32(work() + kForceIds + ld32(c.r[29].w[0] + 0x11C) * 4) : ld32(work() + kKind) == 4 ? ld16(main_row(0)) : kOthers;
    fill(std::min(kingdom, kOthers), player, character_shown(c.r[29].w[0]));
    if (!ld32(kCount)) return 0;
    st32(kTop, ld32(kRow) > 4 ? ld32(kRow) - 4 : 0), keep_in_view();
    st32(kState, kLoading), st32(kStep, 0), st32(kAgain, 0), st32(kLeave, 0), st32(kStill, 0);
    find_place(player, character_shown(c.r[29].w[0]));
    show_values(c, number_of(c, chosen()));
    set(c.r[4], 3);
    return ENTER(0x623E0C);  // the sound, and on as if it had been circle
}

// The figure is about to be loaded, s5 whose
std::uint32_t figure_wanted(Cpu &c) {  // 0x623F38
    if (!here_now()) return 0;
    if (ld32(kState) != kLoading) {  // the game's own page
        if (c.r[21].w[0] - 42 < edited::kPlaces) figure_of_place(c.r[21].w[0] - 42);
        if (const std::uint32_t record = main_record(c.r[21].w[0])) dw5::wear(record, dw5::look_value(record, c.r[18].w[0]));
        return 0;
    }
    if (ld32(kStep) == 0) {  // the painting behind it first: the one without anybody, and back here
        st32(kStep, 1);
        set(c.r[4], 44), set(c.r[31], ENTER(0x623F38));
        return ENTER(0x623050);
    }
    st32(kShown, look(chosen())), st32(work() + kCostumes, 1);
    const std::uint32_t number = number_of(c, chosen());
    if (number < kEach) figure_of_place(number - 42);
    set(c.r[21], number);
    set(c.r[1], work() + 0x10000);
    return 0;
}

// It is being loaded: the first time the screen turns into the page now, afterwards the page is there
std::uint32_t figure_ordered(Cpu &) {  // 0x623F4C
    if (!here_now() || (ld32(kState) == kLoading ? !ld32(kAgain) : ld32(kState) != kClosed || ld32(kAgain) != kWearsAnother)) return 0;
    st32(work() + kFigure, 0);
    return ENTER(0x624014);
}

std::uint32_t figure_waits(Cpu &c) {  // 0x624018
    if (!here_now() || ld32(kState) != kLoading) return 0;
    const std::uint32_t player = c.r[20].w[0] & 1;
    move(c, player);
    if (ld32(kPressed) >> player * 16 & kTriangle) st32(kLeave, 1);
    return 0;
}

std::uint32_t page_input(Cpu &c) {  // 0x624314
    if (!here_now()) return 0;
    if (ld32(kState) == kClosed) return main_input(c, c.r[20].w[0] & 1);
    const std::uint32_t player = c.r[20].w[0] & 1, pressed = ld32(kPressed) >> player * 16;
    if (ld32(kState) == kLoading) st32(kState, kOpen), st32(kStep, 0);
    if (ld32(kState) == kLeaving || pressed & kTriangle || ld32(kLeave)) {
        const std::uint32_t character = character_shown(c.r[29].w[0]);
        if (ld32(kState) != kLeaving) {  // the panel and the painting are those of the chosen character again
            st32(kState, kLeaving), st32(kLeave, 0);
            put_back(c);
            show_values(c, character);
            Guest g(c);
            g.arg(0, character);
            set(c.r[4], g.call(0x13D2B0)), set(c.r[31], ENTER(0x624314));
            return ENTER(0x623050);
        }
        set(c.r[4], 4);
        return ENTER(0x6243E8);
    }
    if (pressed & kCross) {
        set(c.r[4], 2);
        return ENTER(0x624324);
    }
    move(c, player);
    if (look(chosen()) != ld32(kShown) && ld32(kStill) >= 6) {
        st32(kState, kLoading), st32(kAgain, 1), st32(kStep, 1);
        set(c.r[16], work());
        return ENTER(0x623F18);
    }
    return ENTER(0x624570);
}

// The choice is written down: a0 the character
std::uint32_t choice_made(Cpu &c) {  // 0x6246F4
    if (!here_now()) return 0;
    const std::uint32_t player = c.r[20].w[0] & 1;
    if (ld32(kState) == kClosed) {
        if (const std::uint32_t record = main_record(c.r[4].w[0])) {
            choose(player, record), st32(kAgain, 0), set(c.r[4], 47 + player);
            for (std::uint32_t i = 0; i < dw5::looks(record); ++i) st32(work() + kCostumes + 4 + i * 4, dw5::look_value(record, i));  // the game takes one of these now
        }
        return 0;
    }
    if (chosen() & kEdited) return set(c.r[4], number_of(c, chosen())), 0;
    put_back(c);
    choose(player, chosen());
    set(c.r[4], 47 + player);
    return 0;
}

// The painting behind the figure stays dark while another figure is loaded. v0: how dark it is
std::uint32_t stays_dark(Cpu &) {  // 0x624D8C
    return here_now() && ld32(kAgain) && (ld32(kState) == kLoading || ld32(kState) == kOpen || ld32(kAgain) == kWearsAnother) ? ENTER(0x624DA8) : 0u;
}

// How many looks a character may choose from, and how the panels show them: a little man for each, bright. On the select screen 0 is bright and 2 none, on EQUIPMENT and
// PERSONAL (s0 the player, s3 the number) 1 is the one he wears, 0 another and 3 none
bool one_of_them(std::uint32_t number) { return number - 47 < 2 && dw5::is(chosen_by(number - 47)); }
std::uint32_t looks_of(std::uint32_t number) { return dw5::looks(number >= kEach ? number - kEach : chosen_by(number - 47)); }
std::uint32_t looks_asked(Cpu &c) {  // 0x13D0C0
    if (!main_record(c.r[4].w[0]) && !(c.r[31].w[0] == 0x6289E0 && one_of_them(c.r[4].w[0]))) return 0;
    set(c.r[2], looks_of(c.r[4].w[0]));
    return c.r[31].w[0] | kReturn;
}
std::uint32_t looks_before(Cpu &c) {  // 0x13D140: how many he had with fewer points, on the page of the points
    if (ld32(0x629E4C) != 0x2AE2002A || !one_of_them(c.r[4].w[0])) return 0;
    set(c.r[2], looks_of(c.r[4].w[0]));
    return c.r[31].w[0] | kReturn;
}
std::uint32_t panel_filled(Cpu &c) {  // 0x621550, s5 the number
    if (!here_now() || !main_record(c.r[21].w[0])) return 0;
    for (std::uint32_t i = 0; i < 6; ++i) st32(work() + 0x59BC + i * 4, i < looks_of(c.r[21].w[0]) ? 0 : 2);
    return 0;
}
// The row of little men above SELECT MODEL: whoever is not one of the 42 has only the first (a3 where they are drawn, t1 which, s2 how bright)
std::uint32_t bar_filled(Cpu &c) {  // 0x6201B0
    if (here_now() && main_record(ld32(work() + 0x7F24)) && c.r[9].w[0] < looks_of(ld32(work() + 0x7F24))) st8(c.r[7].w[0] + 0x8EB, static_cast<std::uint8_t>(c.r[18].w[0]));
    return 0;
}
// The points after a battle (s7 the number, s0 which of the little men, s1 + 0x6B how bright)
std::uint32_t points_filled(Cpu &c) {  // 0x629E70
    if (ld32(0x629E4C) == 0x2AE2002A && one_of_them(c.r[23].w[0])) st8(c.r[17].w[0] + 0x6B, c.r[16].w[0] < looks_of(c.r[23].w[0]) ? 0x80 : 0);  // that place belongs to the other pages too
    return 0;
}
std::uint32_t page_filled(Cpu &c) {  // 0x23E2C0
    const std::uint32_t player = c.r[16].w[0];
    if (player > 1 || c.r[19].w[0] != 47 + player || !dw5::is(chosen_by(player))) return 0;
    for (std::uint32_t i = 0; i < 6; ++i) st32(0x5E9868 + i * 4, i >= looks_of(c.r[19].w[0]) ? 3 : i == dw5::look_place(chosen_by(player), ld8(0x46EEA9 + player * 8)));
    return 0;
}

// ---------------------------------------------------------------- the 3D figure

// An edited man or woman is put together from parts here; an officer's body is one piece
// The famous ones wear a figure of the editor in battle (dw4ce_looks.cpp), and here they are put together like an edited officer
bool officer_loads() { return ld32(kLoader) >= kEach && ld32(kLoader) < kEach + 0x400; }
// a3: which of the bodies in the row
std::uint32_t figure_costume(Cpu &c) {  // 0x2211A8
    if (officer_loads() && dw5::is(ld32(kLoader) - kEach)) set(c.r[7], dw5::costume(ld32(kLoader) - kEach));
    return 0;
}
std::uint32_t figure_made(Cpu &c) {  // 0x22110C: s3 is the record of the one who is shown, with his body and colour
    st32(kDressed, 0);
    if (officer_loads() && dw5::is(ld32(kLoader) - kEach)) return dw5::figure(c, ld32(kLoader) - kEach), 0;
    if (const std::uint32_t kind = edited::weapon_of_19(ld32(kLoader))) return dw5::figure_armed(c, kind, loot::level_of_own(ld32(kLoader), kind)), 0;
    looks::Shown s;
    if (!officer_loads() || !looks::shown_as(ld32(kLoader) - kEach, s)) return 0;
    figures::show(s.body - 42, static_cast<int>(s.figure));
    st8(c.r[19].w[0] + 4, static_cast<std::uint8_t>(s.body)), st8(c.r[19].w[0] + 5, static_cast<std::uint8_t>(s.colour));
    for (std::uint32_t i = 0; i < 4; ++i) st8(kDressedParts + i, s.parts[i]);
    st32(kDressed, 1);
    return 0;
}
std::uint32_t figure_parts(Cpu &c) {  // 0x2211B0: the parts are the four bytes 0x30 behind s0
    if (!officer_loads()) return 0;
    if (!ld32(kDressed)) return ENTER(0x2211C8);
    set(c.r[16], kDressedParts - 0x30);
    return 0;
}
std::uint32_t figure_parts_gone(Cpu &) { return officer_loads() && !ld32(kDressed) ? ENTER(0x2206B8) : 0u; }  // 0x2206A4

// ---------------------------------------------------------------- the help line

// The game's own line says Force and Character for the two directions; with Additional Officers in it there is only room for Select, as on its other
// lines.
// a3: the text, a0 has been its number and v1 is four times that. 3 to 6 are those of the select screen, 7 that of the page
std::uint32_t help_line(Cpu &c) {  // 0x1B068C
    if (pause::help_text(c) || dw2::help_text(c) || loot::help_text(c) || editor::help_text(c) || !here_now()) return 0;
    const std::uint32_t n = c.r[3].w[0] / 4;
    const std::string force = n == 3 || n == 5 ? "\x1bMG\x1bMFSelect  " : "\x1bMFSelect  ", back = n == 3 || n == 4 ? "  \x1bMBBack" : "";
    std::string text;
    if (n >= 3 && n <= 6) text = force + "\x1bMCModel  \x1bMDAdditional Officers  \x1bMAEnter" + back;
    else if (n == 7 && ld32(kState) != kClosed && ld32(kState) != kLeaving) text = "\x1bMH\x1bMJRotate  \x1bMGSelect  \x1bMFPage  \x1bMAEnter  \x1bMBBack";
    else return 0;
    const std::uint32_t at = kHelp + (n & 7) * 0x80;
    for (std::uint32_t i = 0; i <= text.size(); ++i) st8(at + i, i < text.size() ? static_cast<std::uint8_t>(text[i]) : 0);
    set(c.r[7], at);
    return 0;
}

// ---------------------------------------------------------------- the picture

namespace {

// The game keeps all names as one picture, four in a row, two in the same place with different palettes
void name(Packet &p, std::uint32_t id, int x, int y, std::uint32_t alpha, std::uint32_t colour) {
    const int cell = static_cast<int>(id / 2);
    sprite(p, ld64(0x458F40 + (id & 1) * 8), {cell % 4 * 128, cell / 4 * 20, 128, 20}, {x, y, 128, 20}, alpha, 0xFFC0, false, colour);
}

void draw_list_page(const Cpu &c) {
    const std::uint32_t w = work(), state = ld32(w + kWidget);
    if (state == 4) return;
    const int frame = std::clamp(static_cast<int>(ld32(w + kWidgetFrame)), 0, 16), in = state == 0 ? frame : state == 2 ? 16 - frame : 16;
    if (in <= 0) return;
    const std::uint32_t alpha = static_cast<std::uint32_t>(in * 8);
    const std::uint32_t room = kPackets + (ld32(kBuffer) & 1) * kPacketRoom, box = room, glow = room + 0x800, rest = room + 0xC00;

    Guest g(c);
    g.arg(0, box), g.arg(1, 0x76 - 1), g.arg(2, 1), g.call(0x132C20);
    g.arg(0, box + 0x10), g.call(0x154780);
    g.arg(0, box + 0x10), g.arg(1, 0), g.arg(2, kBoxY), g.arg(3, 0xFFC0);
    set(g.w.r[8], static_cast<std::uint32_t>(kBoxWidth * in / 16)), set(g.w.r[9], kBoxHeight), set(g.w.r[10], 0x10), set(g.w.r[11], static_cast<std::uint32_t>(0x40 * in / 16));
    g.call(0x1548C0);
    link(box, 0x76);

    if (ld32(kOfficerTitle - 0x80) == kLetteringMark && ld32(kOfficerTitle)) {
        const std::uint32_t from = w + kPictures + kTitlePicture * kPictureSize;
        for (std::uint32_t i = 0; i < kPictureSize; i += 8) st64(kTitle + i, ld64(from + i));
        st32(kTitle + 0x120, ld32(kOfficerTitle));
        upload(kTitle);
    }

    const int row = static_cast<int>(ld32(kRow)), top = static_cast<int>(ld32(kTop)), count = static_cast<int>(ld32(kCount));
    if (state == 1) {
        g.arg(0, glow), g.arg(1, 0x36), g.arg(2, 1), g.call(0x132C20);
        g.arg(0, glow + 0x10), g.call(0x153D20);
        g.arg(0, glow + 0x10), g.arg(1, 8), g.arg(2, static_cast<std::uint32_t>(kFirstRow + (row - top) * kRowHeight - 5)), g.arg(3, 0xFFC0);
        set(g.w.r[8], 0xA8), set(g.w.r[9], 30), set(g.w.r[10], 0x60);
        g.call(0x153DA0);
        link(glow, 0x37);
    }

    Packet p(rest);
    const int slide = (in - 16) * 12;
    sprite(p, ld64(w + kPictures + kTitlePicture * kPictureSize + 0x110), {0, 0, 256, 24}, {slide, 0x68, 256, 24}, alpha, 0xFFC0);
    for (int i = 0; i < kRowsShown && top + i < count; ++i) {  // those who fight in this battle in gold
        const std::uint32_t n = static_cast<std::uint32_t>(top + i), colour = ld8(kHere + n) ? 0x408090 : 0x707070;
        if (const std::uint32_t entry = at_row(n); entry & kEdited) {
            const std::string s = edited::name_on_shelf(entry & 0xFF);
            text(p, s.empty() ? "File " + std::to_string((entry & 0xFF) + 1) : s, kNameX + slide, kFirstRow + i * kRowHeight, 150, alpha, 0xFFC0, top + i == row ? 0xA09070u : 0x907860u);
            continue;
        }
        name(p, name_of(at_row(n)), kNameX + slide, kFirstRow + i * kRowHeight, alpha, top + i == row ? colour + 0x101010 : colour);
    }
    if (count > kRowsShown) {  // how much of the list this is
        const int y = kFirstRow, height = kRowsShown * kRowHeight - 4, length = std::max(12, height * kRowsShown / count);
        field(p, {kBoxWidth - 14 + slide, y, 3, height}, 0x000000, alpha / 2, 0xFFC0);
        field(p, {kBoxWidth - 14 + slide, y + (height - length) * top / (count - kRowsShown), 3, length}, 0x90A0A0, alpha, 0xFFC0);
    }
    text(p, std::to_string(row + 1) + " / " + std::to_string(count), kNameX + slide, kFirstRow + kRowsShown * kRowHeight + 4, 150, alpha, 0xFFC0);
    if (count && ld8(kHere + static_cast<std::uint32_t>(row))) text(p, "In battle", 100 + slide, kFirstRow + kRowsShown * kRowHeight + 4, 100, alpha, 0xFFC0, 0x408090);
    link(p.start, p.close());
}

}  // namespace

std::uint32_t figures_drawn(Cpu &c) {  // 0x61FEF0
    if (!here_now() || ld32(kState) == kClosed) return 0;
    draw_list_page(c);
    return c.r[31].w[0] | kReturn;
}

}  // namespace dw4ce::officers
