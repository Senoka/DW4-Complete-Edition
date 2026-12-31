// Five saves for Xtreme Mode (asked for on GitHub, 2026-12-30: to try somebody else without losing a run, and to share the game). The game has one: a block of 0x700 bytes in what is saved
// (0x4658A0; whether there is a run at +0x4C8, who plays at +0x4C9). On the first page of the mode, where NEW GAME stands, L1 and R1 go from one to the next, and the page opens again: it shows
// whose run it is, the mission, the gold and the time by itself. The one that is chosen is the game's own save, the others wait beside the card (<card>.xtreme). Nobody who never presses
// L1 or R1 there has that file, and everything is as in the original.
//
// Which of the five the game's block is stands in the block itself, in two bytes between its tables that the game leaves alone (+0x4AE), so card and file always agree: whoever changes
// without saving has the old one again after a restart, and nothing is lost. When the mode is left the game takes everything back to what was saved last (0x13AA90, from its copy at 0x45B9E0),
// so a change goes into that copy as well.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_guest.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::xtreme {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kSlots = 5, kBlock = 0x4658A0, kSaved = 0x45B9E0 + (kBlock - 0x463EF0), kSize = 0x700, kMark = 0x4AE, kMarked = 0x5A00, kRuns = 0x4C8, kWho = 0x4C9;
constexpr std::uint32_t kPage = 0x36318C, kLoaded = 0x362444, kPressed = 0x362D18, kL1 = 0x400, kR1 = 0x800;
constexpr std::uint32_t kMiddle = 0x465FA0;  // a battle was saved in its middle, and in which mode (+1; 0x11 this one)

struct Slot {
    std::uint32_t used = 0;                                    // there is something in it
    std::array<std::uint8_t, kSize> block{};
    std::array<std::uint8_t, officers::kXtremeKept> gained{};  // and what our own officers have in this mode (dw4ce_officers.cpp)
};
struct Head {
    char mark[4] = {'D', 'W', '4', 'X'};
    std::uint32_t version = 1, slots = kSlots, size = sizeof(Slot);
};
std::array<Slot, kSlots> g_slots;
std::array<std::array<std::uint8_t, dw5::kXtremeKept>, kSlots> g_guests{};  // and the characters of Samurai Warriors: at the end of the file, which older versions do not read
std::string g_file;
bool g_there = false;   // there is a file: somebody has used it
bool g_again = false;   // the page closes only to open again

std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".xtreme"; }
void load() {
    if (g_file == path()) return;
    g_file = path(), g_slots = {}, g_guests = {}, g_there = false;
    std::FILE *f = g_file.empty() ? nullptr : (files::settle(), os::open(g_file, "rb"));
    if (!f) return;
    Head h;
    const Head want;
    std::vector<Slot> all(kSlots);
    if (std::fread(&h, sizeof h, 1, f) == 1 && !std::memcmp(&h, &want, sizeof h) && std::fread(all.data(), sizeof(Slot), kSlots, f) == kSlots) {
        std::copy(all.begin(), all.end(), g_slots.begin()), g_there = true;
        if (std::fread(g_guests.data(), sizeof g_guests, 1, f) != 1) g_guests = {};
        std::fprintf(stderr, "[xtreme] the saves of Xtreme Mode were read\n");
    } else {
        std::fprintf(stderr, "[xtreme] %s is not a file of this version, it is left alone\n", g_file.c_str());
    }
    std::fclose(f);
}
void save() {
    if (path().empty()) return;
    const Head h;
    std::vector<std::uint8_t> file(sizeof h + sizeof g_slots + sizeof g_guests);
    std::memcpy(file.data(), &h, sizeof h), std::memcpy(file.data() + sizeof h, g_slots.data(), sizeof g_slots), std::memcpy(file.data() + sizeof h + sizeof g_slots, g_guests.data(), sizeof g_guests);
    files::keep(path(), std::move(file));
    g_there = true;
}

std::uint32_t slot() {  // which one the game has now
    const std::uint32_t v = ld16(kBlock + kMark);
    return (v & 0xFF00) == kMarked && (v & 0xFF) < kSlots ? v & 0xFF : 0;
}
void put_away() {
    Slot &s = g_slots[slot()];
    s.used = 1;
    for (std::uint32_t i = 0; i < kSize; ++i) s.block[i] = static_cast<std::uint8_t>(ld8(kBlock + i));
    officers::xtreme_kept(s.gained.data());
    if (dw5::on()) dw5::xtreme_kept(g_guests[slot()].data());
}
void change(Cpu &c, std::uint32_t to) {
    put_away();
    if (const Slot &s = g_slots[to]; s.used) {
        for (std::uint32_t i = 0; i < kSize; ++i) st8(kBlock + i, s.block[i]);
        officers::xtreme_keep(s.gained.data()), dw5::xtreme_keep(g_guests[to].data());
    } else {
        Guest(c).call(0x2D9340);  // as on a new card
    }
    st16(kBlock + kMark, static_cast<std::uint16_t>(kMarked | to));
    for (std::uint32_t i = 0; i < kSize; ++i) st8(kSaved + i, ld8(kBlock + i));
    put_away(), save();
    std::fprintf(stderr, "[xtreme] save %u of %u: %s\n", to + 1, kSlots, ld8(kBlock + kRuns) ? ("a run of number " + std::to_string(ld8(kBlock + kWho))).c_str() : "empty");
}

}  // namespace

// 0x1ADF30, what darkens a page, the last a page draws. On the first page of the mode: which save it is, and L1 and R1
std::uint32_t page(Cpu &c) {
    if (pause::drawn(c)) return 0;
    const std::uint32_t at = ld32(kPage);
    if (!at || ld32(kLoaded) != 5 || ld32(at) > 1) return 0;
    load();
    constexpr std::uint32_t kPictures = own::kBars.at, kRoom = 0x2000;  // of the life bars, there are none in a menu
    draw::Packet p(kPictures + (ld32(draw::kBuffer) & 1) * kRoom);
    const bool xbox = settings().xbox;
    draw::text(p, (xbox ? "LB / RB:  Save " : "L1 / R1:  Save ") + std::to_string(slot() + 1) + " of " + std::to_string(kSlots), xbox ? 424 : 444, 36, 200, 0x80);
    const std::uint32_t quads = p.close();
    draw::link(p.start, quads);
    if (ld32(at) != 1 || g_again || ld32(at + 0x1C)) return 0;
    const std::uint32_t pressed = ld32(kPressed) & (kL1 | kR1);
    if (pressed != kL1 && pressed != kR1) return 0;
    Guest g(c);
    if (ld8(kMiddle) && ld8(kMiddle + 1) == 0x11) {  // that battle belongs to the run that is here
        g.arg(0, 7), g.call(0x19A800);
        return 0;
    }
    g.arg(0, 0), g.call(0x19A800);
    change(c, (slot() + (pressed == kR1 ? 1 : kSlots - 1)) % kSlots);
    st32(at + 0x1C, 1), g_again = true;  // the page goes, as after Select and Start
    return 0;
}
// 0x14BEF0: the page was left without a choice
std::uint32_t left(Cpu &) {
    if (!g_again) return 0;
    g_again = false;
    return ENTER(0x14BEC0);
}

// The card is written: so is the save the game has
void to_card() {
    load();
    if (g_there) put_away(), save();
}
// What our officers have in this mode was read from their own file; it may be that of another save
void gained_read() {
    load();
    if (const Slot &s = g_slots[slot()]; g_there && s.used) officers::xtreme_keep(s.gained.data());
}
// Is an officer made in the editor (his number, and the note of dw4ce_edited.cpp which file he is) in one of the saves that wait?
bool plays_elsewhere(const std::function<bool(std::uint32_t, std::uint32_t)> &is_he) {
    load();
    for (std::uint32_t i = 0; g_there && i < kSlots; ++i)
        if (const Slot &s = g_slots[i]; i != slot() && s.used && s.block[kRuns] && is_he(s.block[kWho], officers::xtreme_file_of(s.gained.data()))) return true;
    return false;
}

}  // namespace dw4ce::xtreme
