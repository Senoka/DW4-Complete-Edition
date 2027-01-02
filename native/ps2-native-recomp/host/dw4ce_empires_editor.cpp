// Dynasty Warriors 4 Complete Edition: the weapons of the 19 characters of Samurai Warriors in the officer editor of Empires.
//
// Its page MOTION has four lists (Wei, Wu, Shu, the others), each a count and numbers of two bytes. The 19 stand behind the others there, as kMovesOf19 and their number. The officer himself has a plain
// weapon in the six bits the game knows and theirs in a byte of its own (dw4ce_edited.cpp), so whoever asks for his moves here is told the larger number. The game has the moves and weapons of its own 44
// in memory while the editor is there; those of one of the 19 are read when he is chosen, into the last place of its list of moves, which is free, and the first place for weapons.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/memory.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace dw4ce::empires_editor {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kMade = 0x3C8C28, kPerson = 0x99C0, kFilePage = 0x3C8C38, kSlotChosen = 0x4280, kSlots = 0x4D7520, kSlot = 24;
constexpr std::uint32_t kLists = 0x6B1160, kOthers = 3, kOfOthers = 9, kTheirs = 0x6B1140;  // the four lists; the last one and how many it has
constexpr std::uint32_t kStyleList = 0x5DFD40, kStyles = 0x5DFDC0, kStyleSize = 32, kLastPlace = 44, kEnd = 0x44, kGroups = 0x5DFCE0, kGroupsSize = 0x5E;  // moves that are loaded; what several of them share
constexpr std::uint32_t kFiles = 0x4B9AA0, kLoad = 0x1C86C0, kReady = 0x1C81F0, kFree = 0x1C8CE0, kRoom = 0x12E830;
constexpr std::uint32_t kHeld = 0x3860, kFigures = 6;
// ours: the longer list, what is loaded (+1), what the lists of shared pieces were before
constexpr std::uint32_t kList = dw5::kOfEmpires + dw5::kOfEditor, kLoaded = kList + 0x60, kKept = kList + 0x80;
static_assert((kOfOthers + dw5::kOfSw1) * 2 <= 0x60 && 0x80 + kGroupsSize <= dw5::kOfEditorSize * 3 / 4);

bool g_now = false;

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
bool here_now() { return complete_edition() && !chosen().original && dw5::on() && ld32(0x6A8A00) == 0x27BDFF80u && ld32(0x6A8A20) == 0x8F828970u; }  // the editor's own code is loaded
std::uint32_t person() { return ld32(kMade) + kPerson; }
std::uint32_t slot() { return kSlots + (ld8(ld32(kFilePage) + kSlotChosen) & 3) * kSlot; }
bool there(std::uint32_t of_19) { return of_19 && dw5::samurai_kind(dw5::kFirstKind + of_19 - 1); }
// The larger number for the moves of whoever has these 24 bytes, if they are the plain ones that stand for it
std::uint32_t theirs(std::uint32_t at, std::uint32_t moves) {
    const std::uint32_t of_19 = edited::of_19_in_empires(at);
    return there(of_19) && edited::plain_of_19(of_19 - 1) == moves ? kMovesOf19 + of_19 - 1 : moves;
}

bool telling() {
    static const bool log = std::getenv("DW4_EDITOR_LOG") != nullptr;
    return log;
}

// The moves into the last place of the game's list. False: it is taken
bool load_moves(const Cpu &c, std::uint32_t k) {
    std::uint32_t n = 0;
    while (n < kLastPlace && ld8(kStyleList + n) != kEnd) ++n;
    const std::uint32_t was = ld32(kLoaded), record = kStyles + n * kStyleSize, row = dw5::kFirstMovesInEmpires + k;
    if (n == kLastPlace && !was && ld8(kStyleList + n) != kEnd) return false;
    const std::uint32_t at = was ? ld32(kLoaded + 4) : n, to = was ? kStyles + at * kStyleSize : record;
    Guest g(c);
    if (was) g.arg(0, to), g.call(kFree);
    for (std::uint32_t i = 0; i < kGroupsSize; ++i) was ? st8(kGroups + i, ld8(kKept + i)) : st8(kKept + i, ld8(kGroups + i));
    for (std::uint32_t i = 0; i < kStyleSize; i += 4) st32(to + i, 0);
    st8(kStyleList + at, static_cast<std::uint8_t>(row)), st8(kStyleList + at + 1, kEnd);
    g_now = true;
    g.arg(0, to), g.arg(1, row), g.arg(2, 1), g.call(kLoad);
    g_now = false;
    st16(to + 0x1C, 0x100), st32(to + 0x14, 0);
    g.arg(0, to), g.call(kReady);
    st32(kLoaded + 4, at);
    if (telling()) std::fprintf(stderr, "[editor] %llu: moves of number %u, row %u, in place %u: %X %X %X %X, list %02X %02X\n", static_cast<unsigned long long>(frame_count()), k, row, at, ld32(to), ld32(to + 4), ld32(to + 8), ld32(to + 12), ld8(kStyleList + at), ld8(kStyleList + at + 1));
    return true;
}

}  // namespace

// The mode of the editor begins: what it had loaded went with the rest when it was left
void begins() {
    for (std::uint32_t i = 0; i < dw5::kOfEditorSize; i += 4) st32(kList + i, 0);
}

// The fourth list with the 19 behind it, once the page's code is there. That code stays when the editor is left, its table still names our list the next time, and begins() has emptied that
void offer() {
    constexpr std::uint32_t kCount = kLists + kOthers * 8, kAt = kCount + 4;
    if (!here_now() || !(ld32(kAt) == kTheirs ? ld32(kCount) == kOfOthers : ld32(kAt) == kList && !ld16(kList + (ld32(kCount) - 1) * 2))) return;
    std::uint32_t n = 0;
    for (; n < kOfOthers; ++n) st16(kList + n * 2, ld16(kTheirs + n * 2));
    for (std::uint32_t k = 0; k < dw5::kOfSw1; ++k)
        if (there(k + 1)) st16(kList + n++ * 2, static_cast<std::uint16_t>(kMovesOf19 + k));
    st32(kAt, n > kOfOthers ? kList : kTheirs), st32(kCount, n);
}

// 0x130460, 0x130C80: file a0 is asked for. While something is chosen in the editor it is read at once
std::uint32_t reads_now(Cpu &c) {
    if (!g_now) return 0;
    const std::uint32_t entry = kFiles + c.r[4].w[0] * 8, sectors = (ld32(entry + 4) + disc::kSector - 1) / disc::kSector;
    Guest g(c);
    g.arg(0, 0x40), g.arg(1, sectors * disc::kSector);
    const std::uint32_t at = g.call(kRoom);
    if (at) disc::read(ld32(entry), sectors, g_ram + (at & (kRamSize - 1)));
    set(c.r[2], at);
    return c.r[31].w[0] | kReturn;
}

// 0x143FD0: what moves are called (a0), on the page MOTION and among what he is made of
std::uint32_t name_asked(Cpu &c) {
    constexpr std::uint32_t kOfPerson = 0x6A5628;
    const std::uint32_t moves = c.r[31].w[0] == kOfPerson && here_now() ? theirs(person(), c.r[4].w[0]) : c.r[4].w[0], text = moves - kMovesOf19 < dw5::kOfSw1 ? dw5::name_text(dw5::kSamuraiName + moves - kMovesOf19) : 0;
    return text ? set(c.r[2], text), c.r[31].w[0] | kReturn : 0;
}

// 0x6A6A00: he gets the moves a0. From SELECT FILE he comes piece by piece, and the byte for the 19 is one the game does not know
std::uint32_t moves_set(Cpu &c) {
    constexpr std::uint32_t kFromFile = 0x6A902C;
    if (!here_now()) return 0;
    if (c.r[31].w[0] == kFromFile) return edited::mark_in_empires(person(), theirs(slot(), c.r[4].w[0]) >= kMovesOf19 ? edited::of_19_in_empires(slot()) : 0), 0;
    const std::uint32_t k = c.r[4].w[0] - kMovesOf19;
    edited::mark_in_empires(person(), k < dw5::kOfSw1 ? k + 1 : 0);
    if (k < dw5::kOfSw1) set(c.r[4], edited::plain_of_19(k));
    return 0;
}

// 0x6ABA50: where in the lists do the moves of somebody who is opened stand?
std::uint32_t place_asked(Cpu &c) { return here_now() ? offer(), set(c.r[4], theirs(person(), c.r[4].w[0])), 0 : 0; }

// 0x2370A0: the figure a0 is to have the moves a1. On SELECT FILE they are those of the file, elsewhere those of whoever is being made
std::uint32_t figure_shown(Cpu &c) {
    const std::uint32_t back = c.r[31].w[0];
    if (telling()) std::fprintf(stderr, "[editor] %llu: figure %u gets moves %u from %X, here %d, slot %X %u\n", static_cast<unsigned long long>(frame_count()), c.r[4].w[0], c.r[5].w[0], back, here_now(), slot(), edited::of_19_in_empires(slot()));
    if (here_now() && c.r[5].w[0] < kMovesOf19) set(c.r[5], theirs(back > 0x6A8A00 && back < 0x6A9300 ? slot() : person(), c.r[5].w[0]));
    return 0;
}

// 0x237400: the same, and now it is done: the row of the moves says which weapon belongs to them
std::uint32_t figure_moves(Cpu &c) {
    const std::uint32_t k = c.r[5].w[0] - kMovesOf19;
    if (!here_now() || k >= dw5::kOfSw1) return 0;
    if (!there(k + 1)) return set(c.r[5], edited::plain_of_19(k)), 0;
    if (ld32(kLoaded) != k + 1) {
        if (!load_moves(c, k)) return std::fprintf(stderr, "[editor] no place for the moves of one of the 19\n"), set(c.r[5], edited::plain_of_19(k)), 0;
        for (std::uint32_t i = 0; i < kFigures; ++i) {  // whoever holds the one before puts it down
            const std::uint32_t drawn = ld8(character(i) + 0x196), body = drawn == 0xFF ? 0 : ld32(drawing_records() + drawn * 0x40 + 0x34);
            const auto theirs_ = [](std::uint32_t block) { return block >= dw5::kOfEmpires && block < dw5::kOfEmpires + dw5::kOfEmpiresSize; };
            for (std::uint32_t n = 0; body && (theirs_(ld32(body + kHeld + 8)) || theirs_(ld32(body + kHeld + 12)) || n) && n < 16; n += 4) st32(body + kHeld + n, 0);
        }
        g_now = true, dw5::weapon_in_editor(c, k), g_now = false;
        st32(kLoaded, k + 1);
    }
    set(c.r[5], dw5::kFirstMovesInEmpires + k);
    return 0;
}

}  // namespace dw4ce::empires_editor
