// How the attacks of the characters of Samurai Warriors look, made by that game's own code.
//
// sw1_fx.bin beside the game (mods/build_sw1fx.py, out of the player's own disc) has its program and the pictures of its effects. The program lies in a memory of its own at the
// end of the engine's (ps2/swfx.hpp), its translated code runs there, and only its effects are ever started. What flies, how fast, for how long and whom it hits stays DW4's
// business (dw4ce_dw5.cpp): each of DW4's 64 things that is one of theirs has the same place in the other game's list, is put where DW4 has it in every picture, and its code
// is asked for the look of it. Where the camera is, it learns from DW4; what it draws is hung into DW4's drawing list, its pictures go another way than the game's
// (ps2/second_pictures.hpp). Without the file, or with DW4_SWFX=0, the things look like DW4's own that come nearest (LOOKS in mods/build_sw1.py).

#include "dw4ce_swfx.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_guest_where.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/second_pictures.hpp"
#include "ps2/swfx.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>
#include <vector>

void register_swfx_code();

namespace ps2 {
extern std::uint8_t g_vu0_code[4096];
namespace vu { void code_changed(int unit); }
}

// ---------------------------------------------------------------- what the translated code asks of the engine
namespace ps2::swfx {
namespace {
std::vector<const UnitInfo *> g_units;  // by address >> 14
Cpu g_other;
std::uint32_t g_endless = 0;
constexpr std::uint32_t kBack = 0x200;  // it has no code there
}

std::uint32_t odd(std::uint32_t a) {
    if (a >> 20 == 0x700u) return kScratch + (a & 0x3FFFu);
    if (a >> 28 && (a & 0x1FFFFFFFu) < kSize) return kBase + (a & 0x1FFFFFFFu);  // the same memory by its other names
    static std::set<std::uint32_t> said;
    if (said.size() < 40 && said.insert(a & ~0xFFFu).second)
        std::fprintf(stderr, "[swfx] %llu: no memory at %08X (ra %08X)\n", static_cast<unsigned long long>(frame_count()), a, g_other.r[31].w[0]);
    return kScratch + 0x4000u + (a & 0xFFFu);
}
void register_units(const UnitInfo *units, std::uint32_t count) {
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t k = units[i].base >> 14;
        if (g_units.size() <= k) g_units.resize(k + 1);
        g_units[k] = units + i;
    }
}
void register_modules(const ModuleInfo *, std::uint32_t) {}
void dispatch(Cpu &c, std::uint32_t, std::uint32_t depth) {
    const std::uint32_t pc = c.pc;
    if (pc & kUnwind || pc == kBack) return;
    const UnitInfo *u = pc >> 14 < g_units.size() ? g_units[pc >> 14] : nullptr;
    if (const std::uint16_t id = u ? u->entries[(pc - u->base) >> 2] : 0) return u->function(c, id, depth);
    std::fprintf(stderr, "[swfx] no code at %08X (ra %08X)\n", pc, c.r[31].w[0]);
    c.pc = pc | kUnwind;
}
void call(Cpu &c, std::uint32_t target, std::uint32_t depth) {
    c.pc = target;
    if (depth < 200) swfx::dispatch(c, 0, depth);
}
void bad_entry(Cpu &c, std::uint32_t) { std::fprintf(stderr, "[swfx] bad entry %08X\n", c.pc), c.pc |= kUnwind; }
bool preempt(Cpu &c) {  // a thousand million instructions in one go: something goes round for ever
    if (!g_endless++) std::fprintf(stderr, "[swfx] no end near %08X (ra %08X)\n", c.pc, c.r[31].w[0]);
    c.budget = 0x40000000;
    return g_endless > 1;
}
void syscall(Cpu &, std::uint32_t) {}
void trap(Cpu &, std::uint32_t) {}
void stop(Cpu &c, std::uint32_t pc, const char *what) { std::fprintf(stderr, "[swfx] stopped at %08X: %s\n", pc, what), c.pc = pc | kUnwind; }
std::uint32_t mfc0(Cpu &, std::uint32_t, std::uint32_t) { return 0; }
void mtc0(Cpu &, std::uint32_t, std::uint32_t) {}
void set_interrupts(Cpu &, bool) {}
std::uint32_t eret(Cpu &c) { return c.pc; }
bool cpcond0(Cpu &) { return true; }
void vcallms(Cpu &c, std::uint32_t address) {  // the engine runs these little programs on the registers of the game's processor
    std::swap(c.vu0, g_cpu.vu0);
    ps2::vcallms(g_cpu, address);
    std::swap(c.vu0, g_cpu.vu0);
}
}

namespace dw4ce::swfx {

using namespace ps2;
using ps2::swfx::kBase, ps2::swfx::kSize;

namespace {

constexpr std::uint32_t kVersion = 1, kSector = 2048, kMen = dw5::kOfSw1, kThrows = 32;

// Below its program there is nothing of its own: what we keep there goes into a saved state with the rest
constexpr std::uint32_t kMark = 0x100, kMagic = 0x32465753, kRun = 0x104, kCount = 0x110, kBusy = 0x114, kList = 0x400, kMostPictures = 160;  // of a picture: 32 bytes
constexpr std::uint32_t kHands = 0x1F00, kMostHands = 8;  // whose (+1), the number of the effect
constexpr std::uint32_t kSeen = 0x1C00, kThings = 0x10000, kFile = 0x20000, kFileRoom = 0x20000, kStack = 0x5FFF0, kLists = 0x60000, kListRoom = 0x8000;  // two halves of two views
static_assert(kLists + 4 * kListRoom <= 0x80000 && kThings + 64 * 0xD0 <= kFile && kList + 32 * kMostPictures <= kSeen);
// Its own
constexpr std::uint32_t kProgram = 0x100000, kGp = 0x364AF0, kState = 0x521440, kHalf = 0x70000310, kPacket = 0x70000318, kViews = 0x4938E0, kView = 0x300, kFog = 0x493F04, kFogOnTheWay = 0x69EC10;
constexpr std::uint32_t kModels = 0x80000, kModelRoom = 0x8000, kPersons = 0x14000, kPerson = 0x2E0, kLoadModel = 0x1DF240;  // two models for what they throw; who throws: the two players only
constexpr std::uint32_t kThing = 0xD0, kThingCount = 64, kFace = 0x5211F4;
constexpr std::uint32_t kPictures = 0x1D86B0, kBegin = 0x1D8630, kLooks = 0x2023E0, kGrow = 0x1D8090, kDraw = 0x1D7F90, kSetView = 0x13FED0, kSmoke = 0x277750, kNumber = 0x1D67A0, kStillThere = 0x1D5CE0, kRing = 0x2776B0, kRibbonColours = 0x325730, kRibbonMix = 0x325740;
constexpr std::uint64_t kRibbonPicture = 0x4007F8C5994067A0;
// DW4's
constexpr std::uint32_t kGameThing = 0xA0, kGameHalf = 0x70003FF0, kGameClose = 0x102D10;
// Who throws: in XL the two players, in Empires everybody of the 19 who is in the battle, by his slot (dw5::slot_of), so there this needs more room
std::uint32_t slots() { return running() == Game::Empires ? dw5::kSlots : 2; }
std::uint32_t persons() { return running() == Game::Empires ? 0x90000u : kPersons; }
std::uint32_t joints_of(std::uint32_t slot) { return (running() == Game::Empires ? 0x94000u : 0x15000u) + slot * 0x800; }
std::uint32_t turn_of(std::uint32_t slot) { return (running() == Game::Empires ? 0xA0000u : 0x16000u) + slot * 0x40; }
static_assert(0x90000 + dw5::kSlots * kPerson <= 0x94000 && 0x94000 + dw5::kSlots * 0x800 <= 0xA0000 && 0xA0000 + dw5::kSlots * 0x40 <= kProgram);
constexpr std::uint32_t kFrame = 0x8C0, kDepth = 0x1180 / 32;  // where a battle is drawn and how deep it is, on the card
constexpr std::uint32_t kCardPlace = 0x2F00, kCardPages = 12;  // of the card's memory: where one officer's picture after the other goes, in every picture

struct File {
    struct Part {
        std::uint32_t from, size, number;
    };
    std::vector<std::uint8_t> bytes;
    std::vector<Part> parts;
    const Part *find(std::uint32_t number) const {
        for (const Part &p : parts)
            if (p.number == number) return &p;
        return nullptr;
    }
};
const File &file() {
    static const File all = [] {
        File f;
        if (const char *off = std::getenv("DW4_SWFX"); off && *off == '0') return f;
        if (std::FILE *in = os::open(g_options.game_dir + "/sw1_fx.bin", "rb")) {
            std::fseek(in, 0, SEEK_END), f.bytes.resize(static_cast<std::size_t>(std::ftell(in))), std::fseek(in, 0, SEEK_SET);
            if (std::fread(f.bytes.data(), 1, f.bytes.size(), in) != f.bytes.size()) f.bytes.clear();
            std::fclose(in);
        }
        if (f.bytes.empty()) return f;
        std::uint32_t head[4] = {};
        if (f.bytes.size() > kSector) std::memcpy(head, f.bytes.data(), sizeof head);
        bool good = std::memcmp(head, "SWFX", 4) == 0 && head[1] == kVersion && head[2] > 2 && head[2] < 120;
        for (std::uint32_t k = 0; good && k < head[2]; ++k) {
            std::uint32_t p[4];
            std::memcpy(p, f.bytes.data() + 16 + 16 * k, sizeof p);
            f.parts.push_back({p[0] * kSector, p[1], p[2]});
            good = std::uint64_t{p[0]} * kSector + p[1] <= f.bytes.size();
        }
        good = good && f.parts[0].size <= kSize - kProgram && f.parts[1].size == kMen * kThrows;
        if (good) register_swfx_code();
        else f.bytes.clear(), f.parts.clear();
        std::fprintf(stderr, "[swfx] sw1_fx.bin is %s\n", good ? "here" : "not what this version needs");
        return f;
    }();
    return all;
}

std::uint32_t in(std::uint32_t a) { return ps2::swfx::at(a); }
std::uint32_t get(std::uint32_t a) { return ld32(in(a)); }
float get_f(std::uint32_t a) { return std::bit_cast<float>(ld32(in(a))); }
void set(std::uint32_t a, std::uint32_t v) { st32(in(a), v); }
void set_f(std::uint32_t a, float v) { set(a, std::bit_cast<std::uint32_t>(v)); }
void copy(std::uint32_t to, std::uint32_t game, std::uint32_t n) { std::memcpy(g_ram + in(to), g_ram + game, n); }

const Cpu *g_asks = nullptr;  // DW4's processor while the other code runs
bool g_broken = false;        // a routine did not come back: from then on the looks are DW4's
std::uint32_t g_file = 0;     // whose bytes lie at kFile: the part's place in the file

bool telling() {
    static const bool is = std::getenv("DW4_SWFX_LOG") != nullptr;
    return is;
}
unsigned long long now() { return static_cast<unsigned long long>(frame_count()); }

std::uint32_t run(const Cpu &c, std::uint32_t routine, std::initializer_list<std::uint32_t> args) {
    if (g_broken) return 0;
    Cpu &w = ps2::swfx::g_other;
    const Cpu *asked = std::exchange(g_asks, &c);
    // The little programs for vectors that it calls are DW4's too, byte for byte; but DW4 has others in their place at times
    static std::uint8_t code[2048], data[4096];
    const std::uint8_t *own = file().bytes.data() + file().parts[0].from + 0x235838;
    const bool others = std::memcmp(g_vu0_code, own, 2048) != 0;
    if (others) std::memcpy(code, g_vu0_code, 2048), std::memcpy(g_vu0_code, own, 2048), vu::code_changed(0);
    std::memcpy(data, vu0_data(), 4096);
    w.vu0 = c.vu0, w.fcr31 = c.fcr31, w.budget = 0x40000000;
    for (std::uint32_t i = 0; i < 16; ++i) set(0x70000000 + 4 * i, i % 5 ? 0 : 0x3F800000);  // the game keeps a matrix that turns nothing here
    set(0x70000314, 2);  // a battle is drawn in half pictures (0x13E6A0: 2; 1 with all lines)
    std::size_t r = 4;
    for (const std::uint32_t a : args) set32(w.r[r++], a);
    set32(w.r[28], kGp), set32(w.r[29], kStack), set32(w.r[31], ps2::swfx::kBack);
    w.pc = routine;
    const bool stood = std::exchange(g_clock_stands, true);
    while (w.pc != ps2::swfx::kBack && !(w.pc & kUnwind)) ps2::swfx::dispatch(w, 0, 0);
    g_clock_stands = stood;
    if (w.pc & kUnwind) g_broken = true, std::fprintf(stderr, "[swfx] %08X did not come back (%08X, ra %08X): the looks are DW4's from here on\n", routine, w.pc, w.r[31].w[0]);
    std::memcpy(vu0_data(), data, 4096);
    if (others) std::memcpy(g_vu0_code, code, 2048), vu::code_changed(0);
    g_asks = asked;
    return w.r[2].w[0];
}

}  // namespace
}  // namespace dw4ce::swfx

// The routines that ask for something outside the effects (ANSWERS in mods/build_sw1fx.py); a break elsewhere is only a division by nothing
void ps2::swfx::breakpoint(Cpu &c, std::uint32_t pc) {
    using namespace dw4ce::swfx;
    const auto give = [&](std::uint32_t v) { set32(c.r[2], v); };
    const auto a = [&](std::size_t i) { return c.r[4 + i].w[0]; };
    switch (pc) {
    case 0x140A90: return give(a(0));  // how large a file is: only for the next one
    case 0x140A20: return give(kFile);
    case 0x140AC0: {
        const File::Part *p = file().find(a(0));
        if (p && !a(3)) {  // a model, for good
            const std::uint32_t at = dw4ce::swfx::get(0x5E1DC0) ? kModels + kModelRoom : kModels;
            if (p->size > kModelRoom) return give(0);
            std::memcpy(g_ram + in(at), file().bytes.data() + p->from, p->size);
            return give(at);
        }
        if (!p || p->size > kFileRoom) return std::fprintf(stderr, "[swfx] no file %X\n", a(0)), dw4ce::swfx::set(kFile, 0);
        std::memcpy(g_ram + in(kFile), file().bytes.data() + p->from, p->size);
        g_file = p->from;
        return;
    }
    case 0x13F6B0: {  // a picture for the card: from, where, how wide its memory is, its kind, x, y, width, height
        const std::uint32_t n = get(kCount);
        if (n >= kMostPictures || a(0) < kFile || a(0) >= kFile + kFileRoom) return;
        dw4ce::swfx::set(kList + 32 * n, g_file + a(0) - kFile);
        for (std::uint32_t i = 1; i < 8; ++i) dw4ce::swfx::set(kList + 32 * n + 4 * i, a(i) & 0xFFFFu);
        return dw4ce::swfx::set(kCount, n + 1);
    }
    case 0x161490: {  // how high the ground is
        dw4ce::Guest g(*g_asks);
        ps2::st32(g.scratch, c.f[12]), ps2::st32(g.scratch + 4, 0xC60CA000u), ps2::st32(g.scratch + 8, c.f[13]);
        g.arg(0, g.scratch), g.call(dw4ce::here().ground_at);
        c.f[0] = g.w.f[0];
        return;
    }
    case 0x265470: case 0x265320: case 0x2643C0: return give(a(0));  // the weather draws nothing into the list
    case 0x144780: return give(0);
    default: return;  // memory given back, a sound (dw4ce_dw5.cpp has them), the weather
    }
}

namespace dw4ce::swfx {
namespace {

std::uint64_t g_number = 0;  // the pictures, for the card
std::vector<std::uint32_t> g_ribbons;  // of the view that is being drawn

void send_pictures() {
    std::vector<second::Picture> all;
    for (std::uint32_t n = 0; n < get(kCount); ++n) {
        std::uint32_t r[8];
        for (std::uint32_t i = 0; i < 8; ++i) r[i] = get(kList + 32 * n + 4 * i);
        const std::uint32_t bits = r[3] == 0x14 ? 4 : r[3] == 0x13 ? 8 : r[3] == 2 ? 16 : r[3] == 1 ? 24 : 32, size = r[6] * r[7] * bits / 8;
        if (std::uint64_t{r[0]} + size > file().bytes.size()) { std::fprintf(stderr, "[swfx] picture %u is not in its file\n", n); continue; }
        all.push_back({file().bytes.data() + r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]});
        if (telling() && r[6] > 16) std::fprintf(stderr, "[swfx] picture %u: at %X, width %u, kind %X, %u x %u\n", n, r[1], r[2], r[3], r[6], r[7]);
    }
    g_number = second::set(all, kCardPlace >> 5, kCardPages, 0, kFrame);
}

// Its program is in its memory and its effects are ready; in a state that was loaded they are already
bool ready(const Cpu &c, std::uint32_t who) {
    static const std::uint32_t run_id = static_cast<std::uint32_t>(std::rand() ^ reinterpret_cast<std::uintptr_t>(&c) ^ static_cast<std::uint64_t>(frame_count()) * 0x9E3779B9u) | 1u;
    if (g_broken) return false;
    if (get(kMark) == kMagic) {
        if (get(kRun) != run_id) set(kRun, run_id), send_pictures();
        return true;
    }
    std::memset(g_ram + kBase, 0, kSize);
    std::memcpy(g_ram + in(kProgram), file().bytes.data() + file().parts[0].from, file().parts[0].size);
    set(kGp - 0x7E14, kThings), set(kGp - 0x7918, kDepth), set(kState, 0x103), set(kFace, who), set(0x521214, 4), set(0x521224, 1);
    set(kHalf, 0);
    run(c, kSetView, {0}), run(c, kPictures, {}), run(c, kBegin, {});
    set(kGp - 0x78BC, persons());
    run(c, kLoadModel, {0, who == 5 ? 0u : 1u}), run(c, kLoadModel, {1, 4});  // the balls of light: Kenshin's or the others', and Masamune's
    if (g_broken) return false;
    set(kMark, kMagic), set(kRun, run_id);
    std::fprintf(stderr, "[swfx] the effects of Samurai Warriors are there: %u pictures (frame %llu)\n", get(kCount), now());
    send_pictures();
    return true;
}

// DW4's number of one of theirs -> that of Samurai Warriors
std::uint32_t number_of(std::uint32_t man, std::uint32_t which) {
    return man < kMen && which < kThrows ? file().bytes[file().parts[1].from + man * kThrows + which] : 0xFFu;
}
std::uint32_t number_of(std::uint32_t kind) {
    std::uint32_t place = 0, which = 0;
    return dw5::thrown_of(kind, place, which) ? number_of(dw5::samurai_in(place), which) : 0xFFu;
}

// Whose slot the thing is of
std::uint32_t whose(std::uint32_t it) {
    std::uint32_t place = 0, which = 0;
    if (running() == Game::Xl) return dw5::thrown_of(ld8(it + 0x5A), place, which) ? place : 0;
    const std::uint32_t who = ld32(it + 0x4C), slot = who < people() ? dw5::slot_of(character(who)) : ~0u;
    return slot < dw5::kSlots ? slot : 0;
}

// The character of the battle this slot is of
std::uint32_t person_of(std::uint32_t slot) {
    const std::uint32_t is = slot < 2 ? dw5::first_player() + slot : dw5::kEmpiresRecord + slot - 2;
    for (std::uint32_t who = 0; who < (slot < 2 ? 64u : people()); ++who)
        if (ld32(character(who) + 0x19C) == is) return who;
    return slot < 2 ? 0 : ~0u;
}

// DW4's camera in the other's words. Both make the same matrices of the same numbers, and the picture's depth has the same 16 bits
std::uint32_t g_views[2] = {0, 1};  // DW4's number of each view: 0 for one player, 1 and 2 for two, 4 in a duel; the other game has 0 and 1
bool two_views() { return g_views[0] == 1; }
void camera(std::uint32_t which) {
    const std::uint32_t view = g_views[which], to = kViews + kView * which, m = 0x40 * view;
    using Matrix = std::array<std::array<float, 4>, 4>;
    const auto load = [&](std::uint32_t at) {
        Matrix a;
        std::memcpy(a.data(), g_ram + at + m, 64);
        return a;
    };
    const auto store = [&](std::uint32_t at, const Matrix &a) { std::memcpy(g_ram + in(at), a.data(), 64); };
    // where he looks; with the room beside the picture; to the picture's edges; its dots; all in one
    const auto &at = guests::at().side_matrices;
    const Matrix from = load(at[0]), wide = load(at[1]), there = load(at[2]), screen = load(at[3]), all = load(at[4]);
    const auto length = [](const Matrix &a, int k) { return std::sqrt(a[0][k] * a[0][k] + a[1][k] * a[1][k] + a[2][k] * a[2][k]); };
    const float deep = wide[0][2] * from[0][2] + wide[1][2] * from[1][2] + wide[2][2] * from[2][2];
    Matrix lens{}, dots = screen;
    lens[0][0] = length(wide, 0), lens[1][1] = length(wide, 1), lens[2][2] = deep, lens[2][3] = 1.0f, lens[3][2] = wide[3][2] - deep * from[3][2];
    Matrix plain = lens;
    plain[0][0] = length(there, 0), plain[1][1] = length(there, 1);
    if (!(lens[0][0] > 1e-6f) || !(lens[1][1] > 1e-6f)) return;
    dots[0][0] = screen[0][0] * plain[0][0] / lens[0][0], dots[1][1] = screen[1][1] * plain[1][1] / lens[1][1];
    store(to, from), store(to + 0x40, lens), store(to + 0x80, dots), store(to + 0xC0, wide), store(to + 0x100, all), store(to + 0x140, plain), store(to + 0x180, screen), store(to + 0x1C0, there);
    copy(to + 0x200, at[5] + m, 64), copy(to + 0x280, at[5] + m + 0x30, 16);
    for (std::uint32_t i = 0; i < 3; ++i) set_f(to + 0x290 + 4 * i, get_f(to + 0x280 + 4 * i) + from[i][2] * 1000.0f);
    set_f(to + 0x29C, 1.0f);
    const float sides[] = {0, 0, 640, 224, 2048, 2048, 1, 0.6667f, 64, 350000, 2047.97f, 2047.97f, 0, 2.0f * std::atan(1.0f / plain[1][1]), 112.0f * plain[1][1]};
    for (std::uint32_t i = 0; i < std::size(sides); ++i) set_f(to + 0x2A0 + 4 * i, sides[i]);
    st8(in(to + 0x2DC), static_cast<std::uint8_t>(which));
    st64(in(to + 0x2F0), 639ull << 16 | (two_views() && which ? 112ull : 0ull) << 32 | (two_views() && !which ? 111ull : 223ull) << 48);
    const std::uint32_t far = guests::at().fog + 0x24 * view;  // the fog: from here it begins, there it ends
    const float begins = std::bit_cast<float>(ld32(far + 8)), ends = std::bit_cast<float>(ld32(far + 12));
    set_f(0x69EBA4, ends);  // nothing is begun beyond
    set(kFog + 0x20 * which, ld32(far + 0x20) | 0xFF000000u);
    set_f(kFogOnTheWay, ends > begins ? 255.0f / (ends - begins) : 0.0f), set_f(kFogOnTheWay + 4, begins), set_f(kFogOnTheWay + 8, ends), set_f(kFogOnTheWay + 12, 255.0f);
}

}  // namespace

bool on() { return !file().bytes.empty() && !g_broken; }
bool draws(std::uint32_t man, std::uint32_t which) { return on() && number_of(man, which) != 0xFF; }

// 0x155CB0: once in every picture that is no pause, the effects of DW4 move on; its things have been moved
std::uint32_t moves(Cpu &c) {
    const std::uint32_t list = ld32(guests::at().things), first = dw5::samurai_of(0);
    std::uint32_t who = first < kMen ? first : dw5::samurai_of(1);
    for (std::uint32_t slot = 2; slot < slots(); ++slot)  // (Kenshin's balls of light are his own: when he is there they are the ones)
        if (const std::uint32_t k = dw5::samurai_of(slot); k < kMen && (who >= kMen || k == 5)) who = k;
    if (telling() && now() % 200 == 0) std::fprintf(stderr, "[swfx] %llu: man %d and %d, list %X, on %d\n", now(), static_cast<int>(first), static_cast<int>(dw5::samurai_of(1)), list, on());
    if (who >= kMen || !list || !on() || !ready(c, who)) return 0;
    if (const std::uint32_t left = get(kBusy)) set(kBusy, left - 1);
    for (std::uint32_t i = 0; i < kThingCount; ++i) {
        const std::uint32_t it = list + i * kGameThing, to = kThings + i * kThing, seen = kSeen + 8 * i, number = ld8(it + 0x56) ? number_of(ld8(it + 0x5A)) : 0xFFu;
        if (number == 0xFF) {
            if (get(seen)) st8(in(to + 0x8B), 0), set(seen, 0);
            continue;
        }
        set(kBusy, 60);  // pictures: a ball of light is no effect like the others, and goes on for a moment
        const std::uint32_t age = ld16(it + 0x50);  // (both have in this order: how it is turned, its way in a picture, where it is, where it began)
        if (get(seen) != number + 1 || age < get(seen + 4)) {
            for (std::uint32_t k = 0; k < kThing; k += 4) set(to + k, 0);
            set(to + 0x88, 0x00FFFFFF);
            if (telling()) std::fprintf(stderr, "[swfx] %llu: thing %u is %02X, age %u, for %u pictures\n", now(), i, number, age, ld16(it + 0x52));
        }
        copy(to + 0x30, it, 0x40), set(to + 0x80, whose(it));
        st16(in(to + 0x84), static_cast<std::uint16_t>(age)), st16(in(to + 0x86), ld16(it + 0x52));
        st8(in(to + 0x8B), 1), st8(in(to + 0x8E), static_cast<std::uint8_t>(number));
        set(seen, number + 1), set(seen + 4, age);
    }
    for (std::uint32_t player = 0; player < slots(); ++player) {
        const std::uint32_t at = persons() + player * kPerson, man = dw5::samurai_of(player), is = player > 1 && man >= kMen ? ~0u : person_of(player);
        if (is == ~0u) {
            st8(in(at + 0x256), 0xFF), st8(in(at + 0x20E), 0x32);
            continue;
        }
        const std::uint32_t here = character(is);
        st8(in(at + 0x256), static_cast<std::uint8_t>(man < kMen ? man : 0xFF)), set(at + 0x264, player ? 0 : 0x40000000);
        copy(at, here, 16), copy(at + 0x44, here + 0x84, 4);
        // where his breast is: the flash of the Musou begins there
        const std::uint32_t drawn = ld8(here + 0x196), body = 0x654830 + player * 0x50, joints = joints_of(player), turn = turn_of(player);
        const std::uint32_t his = drawing_records() + drawn * 0x40, page = ld32(kGameHalf) & 1, bones = drawn != 0xFF && man < kMen && ld32(his + 0x28) == is ? ld32(his + 0x10) : 0;
        const std::uint32_t breast = bones && bones < kRamSize ? ld32(bones + 34 * 0x90 + page * 4 + 0x80) : 0;  // (in a scene of the story somebody may be there without a body)
        st8(in(at + 0x20E), static_cast<std::uint8_t>(breast && breast < kRamSize - 64 ? player : 0x32));
        if (!breast || breast >= kRamSize - 64) continue;
        copy(turn, breast, 64);
        set(body + 0x10, joints), set(body + 0x2C, 0x0101), set(joints + 0x630 + 0x80, turn), set(joints + 0x630 + 0x84, turn);
    }
    set(kHalf, ld32(kGameHalf) & 1);
    set(kState, two_views() ? 0x143 : 0x103);
    if (two_views()) camera(1);
    camera(0), run(c, kSetView, {0}), run(c, kLooks, {}), run(c, kGrow, {});
    return 0;
}

// 0x12CB0C: DW4 has drawn its effects in this view (s0). The other's drawing list is hung into DW4's between two marks for the card
std::uint32_t drawn(Cpu &c) {
    const std::uint32_t number = c.r[16].w[0], view = number == 2 ? 1 : 0, half = ld32(kGameHalf) & 1;
    if (number > 5) return 0;
    g_views[view] = number;
    if (!on() || get(kMark) != kMagic || !dw5::taken() || !ready(c, 0)) return 0;
    const std::vector<std::uint32_t> ribbons = std::exchange(g_ribbons, {});
    const bool some = get(0x5A29E0) || get(0x5A2980) || get(kBusy);
    if (!some && ribbons.empty()) return 0;
    camera(view);
    const std::uint32_t list = kLists + kListRoom * (half * 2 + view);
    std::uint32_t from = list;
    for (const std::uint32_t at : ribbons) {  // how long one is says its own first line (0x50, and how much goes to the card); in Empires it is one longer than in Xtreme Legends
        const std::uint32_t direct = ld32(at + 12), many = direct >> 24 == 0x50 ? (direct & 0xFFFF) + 1 : 0x6C;
        set(from, 0x30000000 | many), set(from + 4, at), set(from + 8, 0), set(from + 12, 0), from += 16;
    }
    const std::uint32_t first = from;  // what the other game writes begins here
    set(kPacket, from);
    if (some) run(c, kSetView, {view}), run(c, kDraw, {});
    const std::uint32_t end = get(kPacket);
    if (g_broken || end == list) return 0;
    if (end < list || end > list + kListRoom - 256) return g_broken = true, std::fprintf(stderr, "[swfx] the drawing list is too long, %d bytes\n", static_cast<int>(end - list)), 0;
    for (std::uint32_t t = first; t < end;) {  // its tags name places in the other memory: the card's are the engine's
        const std::uint32_t tag = get(t), id = tag >> 28 & 7, n = tag & 0xFFFF;
        if (id == 3 || id == 5) set(t + 4, in(get(t + 4))), t += 16;
        else if (id == 1) t += 16 + 16 * n;
        else return g_broken = true, std::fprintf(stderr, "[swfx] a tag %08X at %08X that was not expected\n", tag, t), 0;
    }
    static std::uint32_t largest = 0;
    if (end - list > largest && telling()) largest = end - list, std::fprintf(stderr, "[swfx] %llu: a list of %u bytes\n", now(), largest);
    const auto mark = [](std::uint32_t to, std::uint64_t what) {
        for (const std::uint32_t w : {0x10000003u, 0u, 0u, 0u, 0u, 0u, 0x11000000u, 0x50000002u, 0x00008001u, 0x10000000u, 0xEu, 0u, static_cast<std::uint32_t>(what), static_cast<std::uint32_t>(what >> 32),
                                      second::kRegister, 0u})
            st32(to, w), to += 4;
    };
    mark(in(end), 0);
    st32(in(end) + 64, 0x60000000), st32(in(end) + 68, 0), st32(in(end) + 72, 0), st32(in(end) + 76, 0);  // back
    const std::uint32_t packet = here().packet + 0x20 * half;
    Guest g(c);
    g.arg(0, packet), g.call(kGameClose);
    const std::uint32_t to = ld32(packet);
    mark(to, g_number);
    st32(to + 64, 0x50000000), st32(to + 68, in(list)), st32(to + 72, 0), st32(to + 76, 0);  // there
    st32(packet, to + 80);
    return 0;
}

// As 0x24C390 does it: the effect has a number, and goes on for as long as it is asked for
bool hands(Cpu &c, std::uint32_t who, const float *right, const float *left) {
    if (!on() || get(kMark) != kMagic || !ready(c, 0)) return false;
    std::uint32_t at = 0;
    for (std::uint32_t i = 0; i < kMostHands && !at; ++i)
        if (get(kHands + 8 * i) == who + 1) at = kHands + 8 * i;
    if (!right) return at ? set(at, 0), true : true;
    for (std::uint32_t i = 0; i < kMostHands && !at; ++i)
        if (!get(kHands + 8 * i)) at = kHands + 8 * i, set(at, who + 1), set(at + 4, 0xFF);
    if (!at) return false;
    if (get(at + 4) == 0xFF || run(c, kStillThere, {get(at + 4)}) == 0xFF) set(at + 4, run(c, kNumber, {}) & 0xFF);
    if (get(at + 4) == 0xFF) return true;
    for (std::uint32_t i = 0; i < 4; ++i) set_f(kHands + 0x40 + 4 * i, i < 3 ? right[i] : 1.0f), set_f(kHands + 0x50 + 4 * i, i < 3 ? left[i] : 1.0f);
    run(c, kSmoke, {get(at + 4), kHands + 0x40, kHands + 0x50});
    return !g_broken;
}

void ring(Cpu &c, std::uint32_t man, const float *at, std::uint32_t size) {
    if (!on() || get(kMark) != kMagic || !ready(c, 0)) return;
    for (std::uint32_t i = 0; i < 4; ++i) set_f(kHands + 0x40 + 4 * i, i < 3 ? at[i] : 1.0f);
    run(c, kRing, {kHands + 0x40, man, size});
}

bool ribbon(std::uint32_t packet, std::uint32_t sort) {
    if (!on() || get(kMark) != kMagic || g_ribbons.size() > 16) return false;
    st64(packet + 0x20, kRibbonPicture), st64(packet + 0x30, ld64(in(kRibbonMix + 8 * sort))), st32(packet + 0x54, 0x302E4000);  // (DW4's has no picture on it)
    for (std::uint32_t i = 0; i < 34; ++i)
        for (std::uint32_t k = 0; k < 4; ++k) st32(packet + 0x70 + 0x30 * i + 4 * k, ld8(in(kRibbonColours + 4 * sort + k)));
    g_ribbons.push_back(packet);
    return true;
}

// 0x24A328, 0x24A520, 0x24A930: where his breast is, and which of its kinds: 0 to 3 a normal Musou, 4 to 7 the true one, in this order one player's, the first and the second of two
bool musou(Cpu &c, std::uint32_t player, std::uint32_t what, std::uint32_t level) {
    const std::uint32_t man = dw5::samurai_of(player);
    if (man >= kMen || !on() || !ready(c, man)) return false;
    const std::uint32_t at = kHands + 0x40, to = at + 0x10, turn = turn_of(player);
    for (std::uint32_t i = 0; i < 3; ++i) set(at + 4 * i, get(turn + 0x30 + 4 * i));
    set_f(at + 12, 1.0f);
    if (!get_f(at) && !get_f(at + 8)) return false;
    st8(in(0x69B919), static_cast<std::uint8_t>(level - 1));
    const std::uint32_t kind = (level - 1) * 4 + (two_views() ? 1 + player % 2 : 0);
    if (what == 2) {
        const float faces = get_f(persons() + player * kPerson + 0x44);
        set_f(to, std::sin(faces)), set_f(to + 4, 0), set_f(to + 8, std::cos(faces)), set_f(to + 12, 0);
        run(c, 0x262E50, {at, to, man});
    } else {
        run(c, what ? 0x262FA0 : 0x263130, {at, kind});
    }
    set(kBusy, 240);
    if (telling()) std::fprintf(stderr, "[swfx] %llu: Musou, %u of level %u, kind %u\n", now(), what, level, kind);
    return !g_broken;
}

void stands(Cpu &c) {
    if (!on() || get(kMark) != kMagic || !ready(c, 0)) return;
    set(kHalf, ld32(kGameHalf) & 1);
    camera(0), run(c, kSetView, {0}), run(c, kGrow, {});
}

// A battle begins, or the main menu: nothing of the last one is left
void clear() {
    if (!file().bytes.empty()) set(kMark, 0);
}

}  // namespace dw4ce::swfx
