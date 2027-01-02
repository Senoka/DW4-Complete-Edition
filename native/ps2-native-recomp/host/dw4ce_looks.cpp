// UNIQUE OFFICERS, the looks: the most famous of the officers without a face of their own wear the figures of Empires' officer editor, in the colours of their
// army: Zhang Jiao's brothers are strategists in yellow. Who looks how is in mods/unique_looks.txt; it takes none of the files of OFFICER EDIT.
//
// An edited officer is a body (42 or 43 here) with four parts, and the game has a set of parts for each of the two players only. It loads the sets when a battle
// begins, finds places for their pictures, draws them with the body, and gives them back at the end. For the officers there are sets of our own, and at each of
// those four places ours go the same way. The colour is the one of his record, as for everybody.
//
// The game compares a body with 42 and 43 in more than 200 places, so that is what an officer of ours is, by his sex. Only those routines that load the models of
// a battle and give one to somebody hear a number of its own for each of the six figures (kinds::kFirstFigure on; body_asked and model_asked): until 1.5 the two
// bodies were made into two figures, and a battle could not show a third kind.
#include "dw4ce.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <span>
#include <vector>

namespace dw4ce::looks {

using namespace ps2;

namespace {

struct Look { std::uint16_t record; std::uint8_t was_body, was_colour, figure, parts[4], colour; };
#include "dw4ce_looks.inc"

constexpr std::uint32_t kBody = 4, kColour = 5, kFirstBody = 42;
// Empires has all six figures at once, the bodies 42 to 47, and sets for four edited officers beside the players'; its routines for a set are the same ones
struct Of { std::uint32_t records, record, set, begin, load, place, free, drawn_from, faces, lists, send; };
constexpr Of kXl{0x362678, 24, 0x240, 0x20F510, 0x20F420, 0x20F380, 0x20F320, 0x1DDCA0, 0x487BE0, 0x44DD80, 0x1330D0}, kEmpires{0x3C80F4, 26, 0x310, 0x20C2D0, 0x20C140, 0x20C040, 0x20BF70, 0x1DBEE8, 0x500880, 0x4B3800, 0x133450};
bool empires() { return running() == Game::Empires; }
const Of &of() { return empires() ? kEmpires : kXl; }
std::span<const Look> looks() { return empires() ? std::span<const Look>(kEmpiresLooks) : std::span<const Look>(kLooks); }
constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerInBattle = 0x198, kPlayersHere = 0x3626CC;
// ours: which officers have a set in this battle (their place in kLooks, 0xFF ends the list) and their records, and the sets, as large as
// the game's
constexpr std::uint32_t kMarkAt = 0x5130000, kMark = 0x4B4F4F4C, kWho = kMarkAt + 8, kWhose = kMarkAt + 0x20, kSets = 0x5130100, kMostSets = 23;
constexpr std::uint32_t kOwnBodies = kMarkAt + 4;  // 1: the figures of this battle have bodies of their own (not in a state of 1.5 or before)

std::uint32_t record_at(std::uint32_t record) { return ld32(of().records) + record * of().record; }
std::uint32_t sets() {
    std::uint32_t n = 0;
    while (ld32(kMarkAt) == kMark && n < kMostSets && ld8(kWho + n) < looks().size()) ++n;
    return n;
}
std::uint32_t set_at(std::uint32_t i) { return kSets + i * of().set; }
std::uint32_t whose(std::uint32_t i) { return ld16(kWhose + i * 2); }

// The look of this record, or kNobody. Whoever plays an officer the battle does not have gets a copy of his record behind all the others, with his name
constexpr std::uint32_t kNobody = 0xFF;
std::uint32_t look_of(std::uint32_t record) {
    const std::uint32_t at = record_at(record), body = ld8(at + kBody);
    for (std::uint32_t i = 0; i < looks().size(); ++i) {
        const Look &l = looks()[i];
        if (l.record == record || (ld16(record_at(l.record)) == ld16(at) && (body == l.was_body || body - kFirstBody < 6))) return i;
    }
    return kNobody;
}
std::uint32_t played_by(std::uint32_t player) { return empires() ? 543 + player : ld16(kPlayers + player * kPlayerSize + kPlayerInBattle); }

// Is somebody with this record in the battle that is being put together? The game's own routines, as the one that lists the bodies asks them
bool g_scene = false;  // it is a scene of Empires' story that is being put together: its people are in a list of 15
bool fights(Cpu &c, std::uint32_t record) {
    for (std::uint32_t i = 0; g_scene && i < 15; ++i)
        if (ld32(0x69F170 + i * 4) == record) return true;
    if (g_scene) return false;
    for (std::uint32_t side = 0; empires() && side < 2; ++side) {
        const std::uint32_t squads = ld32(0x3C8110 + side * 4), plans = ld32(0x3C8100 + side * 4);
        Guest g(c);
        g.arg(0, side);
        const std::uint32_t count = std::min(g.call(0x1407A0), 255u);
        for (std::uint32_t i = 0; i < count; ++i)
            if (const std::uint32_t plan = ld8(squads + i * 16); plan != 0xFF && ld16(plans + plan * 12 + 2) == record) return true;
    }
    if (empires()) return false;
    Guest g(c);
    for (std::uint32_t side = 0; side < 2; ++side) {
        g.arg(0, side);
        const std::uint32_t count = std::min(g.call(0x1433A0), 255u);
        for (std::uint32_t i = 0; i < count; ++i) {
            g.arg(0, side), g.arg(1, i);
            if (!g.call(0x142990)) continue;
            g.arg(0, side), g.arg(1, i);
            if (g.call(0x1431A0) == record) return true;
        }
    }
    return false;
}

}  // namespace

void as_they_were() {
    if (!ld32(of().records)) return;
    const auto back = [](std::uint32_t record, const Look &l) {
        const std::uint32_t at = record_at(record);
        if (ld8(at + kBody) - kFirstBody >= 6) return;
        st8(at + kBody, l.was_body);
        if (!empires()) st8(at + kColour, l.was_colour);
    };
    for (const Look &l : looks()) back(l.record, l);
    for (std::uint32_t player = 0; player < 2; ++player)
        if (const std::uint32_t look = look_of(played_by(player)); look != kNobody) back(played_by(player), looks()[look]);
}

void battle(Cpu &c, bool wanted) {
    as_they_were();
    st32(kMarkAt, kMark), st8(kWho, 0xFF);
    if (!wanted || (!empires() && !figures::here())) return;
    std::uint32_t n = 0, kinds_of = 0;
    st32(kOwnBodies, !empires());
    const auto dress = [&](std::uint32_t look, std::uint32_t record) {
        const Look &l = looks()[look];
        const std::uint32_t body = empires() ? l.figure : l.figure >= 3;
        if (n >= kMostSets) return;
        for (std::uint32_t k = 0; k < n; ++k)
            if (whose(k) == record) return;
        if (!empires() && !(kinds_of >> l.figure & 1)) figures::dress(l.figure);
        kinds_of |= 1u << l.figure;
        st8(record_at(record) + kBody, static_cast<std::uint8_t>(kFirstBody + body));
        if (!empires()) st8(record_at(record) + kColour, l.colour);  // there everybody has the colour of the one he serves
        st8(kWho + n, static_cast<std::uint8_t>(look)), st16(kWhose + n * 2, static_cast<std::uint16_t>(record)), st8(kWho + n + 1, 0xFF), ++n;
    };
    for (std::uint32_t player = 0; player < 2; ++player)  // whoever is played comes first
        if (const std::uint32_t look = look_of(played_by(player)); (empires() || ld32(kPlayersHere) >> player & 1) && look != kNobody) dress(look, played_by(player));
    for (std::uint32_t i = 0; i < looks().size(); ++i)
        if (n < kMostSets && fights(c, looks()[i].record)) dress(i, looks()[i].record);
    if (n) std::fprintf(stderr, "[looks] %u officers of this battle are figures of the editor, %d kinds\n", n, __builtin_popcount(kinds_of));
}

// The look somebody has in battle, for the 3D figure of the select screen: the body (42 or 43), the figure, the colour, the four parts. False: he is as in the original
bool shown_as(std::uint32_t record, Shown &s) {
    if (empires() || !complete_edition() || chosen().original || !settings().unique || !figures::here()) return false;
    const std::uint32_t look = look_of(record);
    if (look == kNobody) return false;
    const Look &l = looks()[look];
    s = {kFirstBody + (l.figure >= 3), l.figure, l.colour, {l.parts[0], l.parts[1], l.parts[2], l.parts[3]}};
    return true;
}

// For tests, DW4_VISIT=<frame>:<n>:<how near>: where the squad of the n-th of ours is, and what he is called in the log
bool visit(const Cpu &c, std::uint32_t n, float &x, float &z) {
    if (empires() || (n < 1000 && n >= sets())) return false;
    const std::uint32_t wanted = n < 1000 ? whose(n) : n - 1000, figure = n < 1000 ? looks()[ld8(kWho + n)].figure : 0;  // from 1000 on: any record
    for (std::uint32_t i = 1; i < 500; ++i) {  // he is on the field
        const std::uint32_t man = character(i);
        if (ld32(man + 0x19C) != wanted || ld8(man + 0x192) > 48) continue;
        x = std::bit_cast<float>(ld32(man)), z = std::bit_cast<float>(ld32(man + 8));
        std::uint32_t near = 0;
        for (std::uint32_t view = 0; view < 2; ++view)  // the officers' models, 48 for each of the two pictures the game draws in turn
            for (std::uint32_t k = 0, at = ld32(0x36A2F0 - 0x7810 + view * 4); at && k < 48; ++k, at += 0x3A0)
                if (ld8(at + 0x39A) && ld16(at + 0x398) == i) near = ld32(at + 8);
        std::fprintf(stderr, "[looks] visit %u: person %u, his model is the one of body %u, his figure's %u\n", n, i, near >= kinds::kNear ? ld8(kinds::kBodies + (near - kinds::kNear) / 128) : 0, kinds::kFirstFigure + figure);
        return true;
    }
    Guest g(c);
    for (std::uint32_t side = 0; side < 2; ++side) {
        g.arg(0, side);
        const std::uint32_t count = std::min(g.call(0x1433A0), 255u);
        for (std::uint32_t i = 0; i < count; ++i) {
            g.arg(0, side), g.arg(1, i);
            const std::uint32_t squad = g.call(0x142990) ? here().squads + (side * 255 + i) * kSquadSize : 0;
            g.arg(0, side), g.arg(1, i);
            if (!squad || g.call(0x1431A0) != wanted) continue;
            x = std::bit_cast<float>(ld32(squad + 0x10)), z = std::bit_cast<float>(ld32(squad + 0x14));
            std::fprintf(stderr, "[looks] visit %u: record %u, figure %u, side %u, squad %X at %.0f %.0f\n", n, wanted, figure, side, squad, static_cast<double>(x), static_cast<double>(z));
            return true;
        }
    }
    return false;
}

// 0x2DE6E0 in Empires: a scene of the story knows who is in it, and is about to ask for their bodies
std::uint32_t scene(Cpu &c) {
    g_scene = true;
    battle(c, complete_edition() && settings().unique);
    g_scene = false;
    return 0;
}

// 0x1CB0C0 (Empires 0x1C9570): the players' parts are about to be loaded
std::uint32_t parts_loaded(Cpu &c) {
    for (std::uint32_t i = 0; i < sets(); ++i) {
        const Look &l = looks()[ld8(kWho + i)];
        const std::uint32_t set = set_at(i);
        for (std::uint32_t k = 0; k < of().set; k += 8) st64(set + k, 0);
        Guest g(c);
        for (std::uint32_t k = 0; k < 4; ++k) st8(g.scratch + k, l.parts[k]);
        const std::uint32_t body = ld8(record_at(whose(i)) + kBody) - kFirstBody;
        const bool own = !empires() && ld32(kOwnBodies);  // the numbers of the files are in a table with two rows, for the man and the woman
        const figures::Parts was = own ? figures::parts_become(body, l.figure) : figures::Parts{};
        g.arg(0, set), g.arg(1, body), g.arg(2, g.scratch), g.call(of().begin);
        g.arg(0, set), g.call(of().load);
        if (own) figures::parts_back(body, was);
    }
    return 0;
}

// 0x1CABA0 (0x1C8FD0): they are there, and get their places in video memory. A set is sent there each time it is drawn, so all of them have the same place
std::uint32_t parts_placed(Cpu &c) {
    for (std::uint32_t i = 0; i < sets(); ++i) {
        Guest g(c);
        g.arg(0, set_at(i)), g.call(of().place);
    }
    return 0;
}

// 0x1C99E0 (0x1C7FF0): the battle is over
std::uint32_t parts_freed(Cpu &c) {
    for (std::uint32_t i = 0; i < sets(); ++i) {
        Guest g(c);
        g.arg(0, set_at(i)), g.call(of().free);
    }
    st8(kWho, 0xFF);
    return 0;
}

// 0x20F240 (0x20BEA0), a set is drawn: a0 the set. When the people on the field are drawn (from 0x1DDC98) it is the first player's or the second's, and s5 the record of the
// one it is for
std::uint32_t parts_drawn(Cpu &c) {
    if (c.r[31].w[0] != of().drawn_from) return 0;
    std::uint32_t record = c.r[21].w[0];
    if (empires()) record = ld32(ld32(0x3C7E48) + ld16(c.r[19].w[0] + 0x398) * 0x240 + 0x19C);
    for (std::uint32_t i = 0; i < sets(); ++i)
        if (whose(i) == record) c.r[4].sd[0] = static_cast<std::int32_t>(set_at(i));
    return 0;
}

// Their portraits. Empires has one for every figure, colour, head and body of its editor; mods/build_portraits.py takes them from its disc into portraits.bin, with
// the paintings of the results for the officers here. Each gets a block as the game has them from 0x487BE0 on, and a number from kOwnFaces on, by its
// place in the file. Without the file everybody keeps the face he had.
constexpr std::uint32_t kFaceBlock = 0x140, kFacePixels = 64 * 80, kFaceColours = 0x400, kFaces = 432, kPainting = 55 * 2048;
constexpr std::uint32_t kFacesAt = 0x5140000, kFaceSize = 0x1980, kFacePlaces = 64, kOwnFaces = 0x100;
constexpr std::uint32_t kSlots = 0x464578, kSlot = 64, kPlayerNumber = 0x19A;

const std::vector<std::uint8_t> &faces() {
    static const std::vector<std::uint8_t> file = [] {
        std::vector<std::uint8_t> v;
        if (std::FILE *f = os::open(g_options.game_dir + "/portraits.bin", "rb")) {
            std::fseek(f, 0, SEEK_END);
            v.resize(static_cast<std::size_t>(std::ftell(f)));
            std::fseek(f, 0, SEEK_SET);
            if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
            std::fclose(f);
        }
        std::uint32_t head[4]{};
        if (v.size() >= sizeof head) std::memcpy(head, v.data(), sizeof head);
        if (std::memcmp(head, "DW4P", 4) || head[1] != 3 || head[2] != kFaces || v.size() != sizeof head + kFaces * (kFaceColours + kFacePixels) + std::size_t{head[3]} * (4 + kPainting)) v.clear();
        return v;
    }();
    return file;
}
std::uint32_t number_of(const Look &l) { return l.figure * 54u + l.colour * 9u + l.parts[0] * 3u + l.parts[1]; }

// Every portrait on the screen needs a place of its own: the card reads them only when the whole picture is told. The one not shown for the longest time makes room.
// (Until 1.8.1 the place came from the number, by the remainder of 64: OFF13 and OFF23 side by side both had the face of the second.)
std::uint32_t face_place(std::uint32_t face) {
    static std::array<std::uint64_t, kFacePlaces> shown{};
    constexpr std::uint32_t kIs = kFaceBlock + kFaceColours + kFacePixels;
    std::uint32_t place = 0;
    for (std::uint32_t i = 0; i < kFacePlaces; ++i) {
        if (ld32(kFacesAt + i * kFaceSize + kIs) == face) { place = i; break; }
        if (shown[i] < shown[place]) place = i;
    }
    shown[place] = frame_count() + 1;
    return kFacesAt + place * kFaceSize;
}

std::uint32_t face_block(std::uint32_t face) {
    const std::uint32_t number = face - kOwnFaces;
    const std::uint8_t *his = dw5::portrait(face);
    if (!his && (face < kOwnFaces || number >= kFaces || faces().empty())) return 0;
    const std::uint32_t block = face_place(face), data = block + kFaceBlock, pixels = data + kFaceColours, is = pixels + kFacePixels, model = of().faces + 44 * kFaceBlock;
    if (ld32(is) != face) {
        const std::uint8_t *face_there = his ? his : &faces()[16 + number * std::size_t{kFaceColours + kFacePixels}];
        for (std::uint32_t k = 0; k < kFaceBlock; k += 4) st32(block + k, ld32(model + k));
        for (std::uint32_t i = 0; i < kFaceColours + kFacePixels; ++i) st8(data + i, face_there[i]);
        st32(block + 0x120, pixels), st32(block + 0x130, data), st32(is, face);
    }
    return block;
}

// The painting of the results, 55 sectors as the game loads them, to `file`
bool painted(std::uint32_t face, std::uint32_t file) {
    if (const std::vector<std::uint8_t> *his = dw5::painting(face)) {
        for (std::uint32_t i = 0; i < his->size(); ++i) st8(file + i, (*his)[i]);
        return true;
    }
    if (face < kOwnFaces || faces().empty()) return false;
    for (std::size_t at = 16 + kFaces * std::size_t{kFaceColours + kFacePixels}; at < faces().size(); at += 4 + kPainting) {
        std::uint32_t number;
        std::memcpy(&number, &faces()[at], 4);
        if (number != face - kOwnFaces) continue;
        for (std::uint32_t i = 0; i < kPainting; ++i) st8(file + i, faces()[at + 4 + i]);
        return true;
    }
    return false;
}

std::uint32_t face_of_slot(std::uint32_t at) {  // by figure, colour, head and chest of the 64 bytes there
    // (6 and 7 are the man and the woman of Xtreme Legends' own editor: no portrait in either game, drawn from their models by mods/draw_portraits.py)
    const std::uint32_t number = (ld8(at + 0x3D) & 0x7F) * 54 + ld8(at + 0x1D) * 9 + ld8(at + 0x30) * 3 + ld8(at + 0x31);
    return ld8(at + 0x3D) & 0x80 && number < kFaces ? kOwnFaces + number : 0;
}

// The same for one of the stories to load (0x21C3EC, s7 which): a place stands for somebody else by now, perhaps
std::uint32_t face_of_story(std::uint32_t story) {
    const std::uint32_t file = edited::in_story(story);
    if (!file || chosen().original || faces().empty()) return 0;
    const std::array<std::uint8_t, 64> him = edited::person(file & 0x7F);
    const std::uint32_t number = (him[0x3D] & 0x7F) * 54u + him[0x1D] * 9u + him[0x30] * 3u + him[0x31];
    return him[0x3D] & 0x80 && number < kFaces ? kOwnFaces + number : 0;
}

// An officer made in the editor of dw4ce_editor.cpp has one as well, when a player plays him; those of the original's editor keep its silhouette
std::uint32_t face_of_edited(std::uint32_t record) {
    for (std::uint32_t player = 0; player < 2 && !empires(); ++player) {
        const std::uint32_t slot = ld8(kPlayers + player * kPlayerSize + kPlayerNumber) - kFirstBody, at = kSlots + slot * kSlot;
        if (played_by(player) != record || slot > 3 || ld8(record_at(record) + kBody) - kFirstBody > 1 || !(ld8(at + 0x3D) & 0x80) || chosen().original || faces().empty()) continue;
        if (const std::uint32_t face = face_of_slot(at)) return face;
    }
    return 0;
}

// The number of this officer's own portrait, 0 if he has none
std::uint32_t face_of(std::uint32_t record) {
    if (dw5::is(record)) return dw5::face(ld8(record_at(record) + kBody));
    if (const std::uint32_t face = face_of_edited(record)) return face;
    const std::uint32_t look = look_of(record);
    if (!settings().unique || look == kNobody || faces().empty()) return 0;
    Look l = looks()[look];
    if (empires()) l.colour = std::min<std::uint8_t>(ld8(record_at(record) + kColour), 5);
    return kOwnFaces + number_of(l);
}

// In the menus only the number is known: is it a player who has it?
std::uint32_t face_of_player(std::uint32_t portrait) {
    for (std::uint32_t player = 0; player < 2; ++player) {
        const std::uint32_t record = played_by(player), face = face_of(record), look = look_of(record);
        if (face && (ld8(record_at(record) + kBody) == portrait || (portrait - kFirstBody < 2 && face_of_edited(record)) || (look != kNobody && looks()[look].was_body == portrait))) return face;
    }
    return 0;
}

// By who somebody is on the menus: 42 to 45 are the officers of the editor, 47 and 48 the others
std::uint32_t face_of_number(std::uint32_t number) {
    if (chosen().original || faces().empty()) return 0;
    return officers::made(number) ? face_of_slot(kSlots + (number - kFirstBody) * kSlot) : officers::officer(number) ? face_of(officers::record_of_player(number)) : 0;
}

// "Continue" on the main menu: player s3 of the battle that was saved in the middle, by the number at 0x3728 behind s1 (dw4ce_officers.cpp, continue_who). No
// battle is there yet, only what was saved
std::uint32_t face_continued(const Cpu &c) {
    constexpr std::uint32_t kSavedPlayers = 0x466568, kRecord = 0x196, kFirstOfficer = 47;
    const std::uint32_t player = c.r[19].w[0], number = ld32(c.r[17].w[0] + 0x3728);
    if (player > 1 || faces().empty() || chosen().original) return 0;
    if (number == kFirstOfficer + player) return face_of(ld16(kSavedPlayers + player * kPlayerSize + kRecord));
    return number - kFirstBody < 4 ? face_of_slot(kSlots + (number - kFirstBody) * kSlot) : 0;
}

// 0x13D2B0 says which portrait the character a0 has: 0 to 41, from 42 on the edited officers in use. The select screen keeps that number for each face of its row, for
// the large one and for the panel; there an officer of our editor gets his own. So do the pages that send the portrait of a player right after asking: EQUIPMENT, PERSONAL
// and CHANGE CHARACTER (0x23D638) and two of the results, where a famous officer has his as well (until 1.8.1 these had the plain one). Everywhere else the
// number is also that of a painting, so it stays the outline.
std::uint32_t g_select_face = 0;  // the own face of whoever was asked for last on the select screen. Its large picture is ordered right after that (0x623050)
std::uint32_t face_asked() { return std::exchange(g_select_face, 0); }
std::uint32_t face_of_character(Cpu &c) {
    constexpr std::uint32_t kAsks = 0x0C04F4AC;  // a call of it; the results are an overlay
    const std::uint32_t number = c.r[4].w[0], slot = number - kFirstBody, from = c.r[31].w[0];
    g_select_face = slot < 4 ? face_of_number(number) : 0;
    if (number >= officers::kEach && dw5::is(number - officers::kEach)) return c.r[2].sd[0] = static_cast<std::int32_t>(ld8(record_at(number - officers::kEach) + kBody)), from | 1u;
    const bool page = from == 0x23D638 || from == 0x621ED0 || from == 0x6371F8, select = from == 0x621E30 || from == 0x623188 || from == 0x625BF0;
    if (slot > 6 || (!page && !(select && slot < 4)) || ld32(from - 8) != kAsks || chosen().original || faces().empty()) return 0;
    const std::uint32_t face = page ? face_of_number(number) : face_of_slot(kSlots + slot * kSlot);
    if (!face) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(face);
    return from | 1u;
}

// The menus of the Xtreme mode show who plays it. There is no battle yet, so he is in none of the players' places; the mode keeps his number and we his record
std::uint32_t face_of_xtreme(std::uint32_t portrait, std::uint32_t back) {
    static constexpr std::uint32_t kMenus[] = {0x61E520, 0x61FFA0, 0x627750, 0x62892C, 0x628DAC, 0x62C984};
    if (std::find(std::begin(kMenus), std::end(kMenus), back) == std::end(kMenus) || chosen().original || faces().empty()) return 0;
    if (const std::uint32_t slot = officers::xtreme_number() - kFirstBody; slot < 4) return portrait - kFirstBody < 2 ? face_of_slot(kSlots + slot * kSlot) : 0;
    const std::uint32_t record = officers::xtreme_record();
    if (!record || record >= 0x400) return 0;
    const std::uint32_t plain = ld8(record_at(record) + kBody);
    return portrait == plain || (plain > 60 && portrait == 48) ? face_of(record) : 0;
}

// Menus that show somebody chosen from a list (select screen, encyclopedia, options): the outline there is an edited officer as such, not whoever was played last.
// (Until 1.7 all of them had the face of the one from the battle before.)
bool from_a_list(std::uint32_t back) {
    static constexpr std::uint32_t kLists[] = {0x621A80, 0x621CA8, 0x6227CC, 0x625E88, 0x6254A4, 0x61C7C0, 0x61D55C, 0x625BD4, 0x625D00, 0x625E50};
    return std::find(std::begin(kLists), std::end(kLists), back) != std::end(kLists);
}

// Whose body was asked for last by his place in a squad (body_asked): only the number of the figure comes back from there
std::uint32_t g_asked[2] = {0xFFFF, 0xFFFF};

// The page UNIT INFO asks for the leader of the squad that way: his own portrait, or the one he had. (Until 1.8.1 Ling Tong and Ma Dai were outlines there.)
std::uint32_t face_of_leader(std::uint32_t body) {
    const std::uint32_t record = g_asked[body];
    if (record >= ld32(of().records + 4) || chosen().original) return 0;
    if (const std::uint32_t face = face_of(record)) return face;
    const std::uint32_t look = look_of(record);
    return look != kNobody ? looks()[look].was_body : 0;
}

// 0x153160 sends the portrait with the number a0
std::uint32_t face_sent(Cpu &c) {
    if (const std::uint32_t face = dw5::face(c.r[4].w[0])) c.r[4].sd[0] = static_cast<std::int32_t>(face);
    if (!empires() && c.r[31].w[0] == 0x17E500) c.r[4].sd[0] = static_cast<std::int32_t>(dw5::bar_face(c.r[4].w[0]));  // the player's life bar
    if (!empires() && c.r[31].w[0] == 0x226F6C && c.r[4].w[0] - kFirstBody < 2)
        if (const std::uint32_t face = face_of_leader(c.r[4].w[0] - kFirstBody)) c.r[4].sd[0] = static_cast<std::int32_t>(face);
    // where only a number was kept, the outline of an edited officer stands for the player who is one
    const std::uint32_t continued = empires() ? 0 : c.r[31].w[0] == 0x1F6AB4 ? face_continued(c) : c.r[31].w[0] == 0x21C3EC ? face_of_story(c.r[23].w[0]) : 0;
    // the rankings of the Xtreme mode, s3 the place
    const std::uint32_t ranked = !empires() && (c.r[31].w[0] == 0x61FFA0 || c.r[31].w[0] == 0x62C984) ? officers::xtreme_rank_face(c.r[19].w[0]) : 0;
    if (ranked) c.r[4].sd[0] = static_cast<std::int32_t>(ranked);
    const std::uint32_t xtreme = !empires() && !continued && !ranked ? face_of_xtreme(c.r[4].w[0], c.r[31].w[0]) : 0;
    if (!empires() && c.r[31].w[0] == 0x21C3EC)
        if (const std::uint32_t record = edited::officer_in_story(c.r[23].w[0], 0); record != edited::kNobody) c.r[4].sd[0] = static_cast<std::int32_t>(officers::portrait_of(record));
    const std::uint32_t number = c.r[4].w[0], block = face_block(continued ? continued : xtreme ? xtreme : !empires() && number - kFirstBody < 2 && !from_a_list(c.r[31].w[0]) ? face_of_player(number) : number);
    static const bool log = std::getenv("DW4_FACES") != nullptr;  // which place asks for which portrait, and what it gets
    if (static std::map<std::uint64_t, std::uint32_t> told; log && (!told.count(std::uint64_t{c.r[31].w[0]} << 32 | number) || told[std::uint64_t{c.r[31].w[0]} << 32 | number] != block)) {
        told[std::uint64_t{c.r[31].w[0]} << 32 | number] = block;
        std::fprintf(stderr, "[faces] frame %llu: %X asks for %u, %s %X | player 1: in battle %u, record %u, number %u\n", static_cast<unsigned long long>(frame_count()), c.r[31].w[0], number,
                     block ? "gets" : "as in the original", block ? ld32(block + kFaceBlock + kFaceColours + kFacePixels) : 0u, ld16(kPlayers + kPlayerInBattle), ld16(kPlayers + 0x196), ld8(kPlayers + kPlayerNumber));
    }
    if (!block) return 0;
    const std::uint32_t list = of().lists + ld32(0x70003FF0) * 0x20;
    Guest g(c);
    g.arg(0, list), g.arg(1, block), g.call(of().send);
    return c.r[31].w[0] | 1u;
}

// Empires: 0x14F170 sends the portrait of the record a0, 0x14F220 says its number, 0x14F270 sends one by the number (face_sent)
std::uint32_t face_sent_of(Cpu &c) {
    const std::uint32_t face = face_of(c.r[4].w[0]);
    if (!face) return 0;
    c.r[4].sd[0] = static_cast<std::int32_t>(face);
    return face_sent(c);
}
std::uint32_t face_asked(Cpu &c) {
    const std::uint32_t face = face_of(c.r[4].w[0]);
    if (!face) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(face);
    return c.r[31].w[0] | 1u;
}
// The bar of the player has a picture of another form. 0x14F2F0 loads the one of the record a0, for edited officers from the 42nd of its archive on in the order of the
// portraits; at 0x14F380 a1 is the first sector
std::uint32_t g_bar;
std::uint32_t bar_wanted(Cpu &c) { return g_bar = face_of(c.r[4].w[0]), 0; }
std::uint32_t bar_loaded(Cpu &c) {
    if (g_bar) c.r[5].sd[0] = static_cast<std::int32_t>((g_bar - kOwnFaces + 42) * 3);
    g_bar = 0;
    return 0;
}

// Empires' larger pictures. Its loaders wait for the disc, so they have to be called by the game itself: at 0x1513C4 and 0x1513D8 it is about to load the one of
// whoever speaks on the map (a0 the archive, a2 the first sector, s3 the record). 0x20BD80 loads the same for an edited officer and 0x20BB10 the painting of the
// results (a0 his place, which is the record less 42: ours are taken for one there; a1 where to, a2 whether it may take its time), and we go to the loader at once
std::uint32_t talker_loaded(Cpu &c) {
    if (const std::uint32_t face = face_of(c.r[19].w[0])) c.r[4].sd[0] = 0x10, c.r[6].sd[0] = static_cast<std::int32_t>((face - kOwnFaces) * 25);
    return 0;
}
std::uint32_t large_loaded(Cpu &c, std::uint32_t archive, std::uint32_t sectors) {
    const std::uint32_t face = face_of(c.r[4].w[0] + kFirstBody);
    if (!face) return 0;
    const bool later = c.r[6].w[0] != 0;
    c.r[4].sd[0] = archive, c.r[6].sd[0] = static_cast<std::int32_t>((face - kOwnFaces) * sectors), c.r[7].sd[0] = sectors;
    return (later ? 0x1305A0u : 0x131010u) | 1u;
}
std::uint32_t talker_edited(Cpu &c) { return large_loaded(c, 0x10, 25); }
std::uint32_t painting_edited(Cpu &c) { return large_loaded(c, 0x11, 55); }
// 0x13E7A0, the body of a record: the results choose a voice by it, and after that his painting; an edited officer's comes from painting_edited
std::uint32_t body_asked_empires(Cpu &c) {
    if (c.r[31].w[0] == 0x6A94E8 && face_of(c.r[4].w[0])) return c.r[2].sd[0] = kFirstBody, c.r[31].w[0] | 1u;
    if (c.r[31].w[0] != 0x6A92A8) return 0;
    const std::uint32_t look = look_of(c.r[4].w[0]);
    if (look == kNobody) return 0;
    c.r[2].sd[0] = looks()[look].was_body;
    return c.r[31].w[0] | 1u;
}

// 0x17E030: the portrait beside what somebody says. Those who say it have asked for the speaker's body right before, some of them also to choose what is said, so
// it is still the one of the figure; body_asked has kept whose it was
std::uint32_t face_speaks(Cpu &c) {
    const std::uint32_t body = c.r[4].w[0] - kFirstBody, from = c.r[31].w[0];
    const std::uint32_t record = from == 0x181268 || from == 0x1815B8 ? c.r[18].w[0] : body < 2 ? g_asked[body] : 0xFFFF;
    if (record >= ld32(of().records + 4)) return 0;
    std::uint32_t face = face_of_edited(record);
    for (std::uint32_t i = 0; !face && i < sets(); ++i)
        if (whose(i) == record && !(face = face_of(record))) face = kLooks[ld8(kWho + i)].was_body;
    if (face) c.r[4].sd[0] = static_cast<std::int32_t>(face);
    return 0;
}

// 0x13E230 says which body a record (a0) has. Life bars and messages take a silhouette for the edited officers' two; ours have a portrait of their own, or the
// face they had
// The body whose model he has, 0 if he is not one of ours
std::uint32_t model_of(std::uint32_t record) {
    if (!ld32(kOwnBodies)) return 0;
    for (std::uint32_t i = 0; i < sets(); ++i)
        if (whose(i) == record) return kinds::kFirstFigure + looks()[ld8(kWho + i)].figure;
    return 0;
}
// How long the legs of a body are: whoever's hips are more than 30 above that in most blows is taken to fall (0x1D832C). Moves put the hips as high as the legs of their owner need it, and
// Xiao Qiao's are 33 shorter than Lu Bu's: with his weapon she broke off in the third blow. In the game's own pairs of body and moves the difference is 23 at most, those stay as they are
float legs(std::uint32_t body) { return std::bit_cast<float>(ld32(ld32(0x36A2F0 - 0x77F8) + (body < 44 ? body * 3 : body + 0x58) * 0x90 + 0x80)); }
std::uint32_t falls_as(std::uint32_t person, std::uint32_t body) {
    constexpr float kOurs = 24;
    const std::uint32_t of = dw5::body_of_moves(person), moves = of ? of : ld8(record_at(ld32(person + 0x19C)) + 6);
    return (of || moves < 42) && moves != body && legs(moves) - legs(body) > kOurs ? moves : body;
}
// 0x1C8AD0 says which body somebody on the field (a0) has. For his model, how tall he is and how his clothes swing it is the one of his figure
std::uint32_t model_asked(Cpu &c) {
    constexpr std::uint32_t kForModels[] = {0x1CB8D8, 0x1CEAFC, 0x1D76D8, 0x1D7764, 0x1D82F0, 0x1E1DC0}, kPeople = 0x36A2F0 - 0x7F30, kFalls = 0x1D82F0;
    if (std::find(std::begin(kForModels), std::end(kForModels), c.r[31].w[0]) == std::end(kForModels)) return 0;
    const std::uint32_t person = ld32(kPeople) + c.r[4].w[0] * 0x230;
    std::uint32_t body = model_of(ld32(person + 0x19C));
    if (c.r[31].w[0] == kFalls)
        if (const std::uint32_t own = body ? body : ld8(person + 0x192), as = falls_as(person, own); as != own) body = as;
    if (!body) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(body);
    return c.r[31].w[0] | 1u;
}
std::uint32_t body_asked(Cpu &c) {
    constexpr std::uint32_t kForLoading[] = {0x1C9C9C, 0x1CBDD0, 0x1CBE90, 0x1CBF90, 0x1CC0D4};  // the bodies a battle needs are listed
    if (std::find(std::begin(kForLoading), std::end(kForLoading), c.r[31].w[0]) != std::end(kForLoading)) {
        const std::uint32_t body = model_of(c.r[4].w[0]);
        if (!body) return 0;
        c.r[2].sd[0] = static_cast<std::int32_t>(body);
        return c.r[31].w[0] | 1u;
    }
    constexpr std::uint32_t kForFaces[] = {0x17F680, 0x181198, 0x181334, 0x182C20, 0x1874F4, 0x188938, 0x23932C}, kBySquad = 0x142A68;
    if (const std::uint32_t body = ld8(record_at(c.r[4].w[0]) + kBody) - kFirstBody; c.r[31].w[0] == kBySquad && body < 2) g_asked[body] = c.r[4].w[0];
    if (std::find(std::begin(kForFaces), std::end(kForFaces), c.r[31].w[0]) == std::end(kForFaces)) return 0;
    // the two in the middle also choose by the body what he says, and get the portrait in face_speaks
    const bool chooses = c.r[31].w[0] == 0x181198 || c.r[31].w[0] == 0x181334;
    std::uint32_t face = chooses ? 0 : face_of_edited(c.r[4].w[0]);
    for (std::uint32_t i = 0; !face && i < sets(); ++i)
        if (whose(i) == c.r[4].w[0] && (chooses || !(face = face_of(whose(i))))) face = kLooks[ld8(kWho + i)].was_body;
    if (!face) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(face);
    return c.r[31].w[0] | 1u;
}

}  // namespace dw4ce::looks
