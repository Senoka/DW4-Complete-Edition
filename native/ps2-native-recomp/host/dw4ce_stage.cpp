// STAGE DIFFICULTY (SETTINGS, Xtreme Legends only): in Free Mode the player says how hard the map is.
//
// Every battle has one number for that, 0 to 5 (0x336C80, asked for by 0x14BE30). It goes into 0x46ECF9 when the battle is set up, and all that makes a map
// hard goes by it together with the setting DIFFICULTY (0 to 2): how strong the enemy is, how he fights, what is found. The map shows the sum as flames. So
// another answer at 0x14BE30 is all it takes, and the balance is the game's own. The sum has to stay in the game's tables, 0 to 7.
//
// On the map, where the sides stand: Cross first lets the player choose the flames with left and right, the second Cross goes on. Triangle goes back.
#include "dw4ce_loot.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace dw4ce::stage {

using namespace ps2;

namespace {
#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u, kPage = 0x363114, kSide = 0x13B1C, kBattle = 0x13B80, kFlames = 0x13B90, kMode = 0x46ECFA, kFreeMode = 5;
constexpr std::uint32_t kOurs = own::kStage.at;  // a piece of the picture for each of the two buffers
constexpr int kHardest = 7;
bool g_choosing = false;
std::uint32_t g_before = 0;  // what the map shows by itself

bool on() { return running() == Game::Xl && complete_edition() && settings().stage_choice; }
bool module_there() { return ld32(0x6275A0) == 0x8F838A28u; }  // the map is in a part of the program that is loaded for it
int setting() { return ld8(0x46ECFB) & 3; }
// What the setting DIFFICULTY adds: novice and easy nothing, normal 1, hard and expert 2
int added(const Cpu &c) {
    static constexpr int kAdded[] = {0, 0, 1, 2, 2};
    Guest g(c);
    return kAdded[std::min<std::uint32_t>(g.call(0x13C0D0), 4)];
}
std::uint32_t with_sound(Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(0x19A800);
    return ENTER(0x627700);
}
}  // namespace

void forget() { g_choosing = false; }

// 0x6275A0: the box with the sides is open, the buttons are looked at
std::uint32_t box_input(Cpu &c) {
    if (!on() || !module_there()) return 0;
    const std::uint32_t page = ld32(kPage), side = ld32(page + kSide) & 3, at = page + kFlames + side * 4, pressed = ld32(0x362D18), repeated = ld32(0x362D1C);
    if (!g_choosing) {
        if (!(pressed & 0x4000)) return 0;
        g_choosing = true, g_before = ld32(at);
        return with_sound(c, 3);
    }
    const int now = static_cast<int>(ld32(at)), least = added(c);
    if (pressed & 0x1000) {
        st32(at, g_before), g_choosing = false;
        return with_sound(c, 4);
    }
    if (pressed & 0x4000) {
        g_choosing = false;
        loot::keep_stage(ld32(page + kBattle + side * 4), std::clamp(now - least, 0, kHardest));
        std::fprintf(stderr, "[stage] battle %u is played with %d flames, %u by itself\n", ld32(page + kBattle + side * 4), now + 1, g_before + 1);
        return 0;  // and the game goes on by itself
    }
    if (repeated & 0xA0) {
        const int next = std::clamp(now + (repeated & 0x20 ? 1 : -1), least, kHardest);
        if (next != now) return st32(at, static_cast<std::uint32_t>(next)), with_sound(c, 0);
    }
    return ENTER(0x627700);
}

// 0x14BE30: how hard is the battle a0? Asked when it is set up
std::uint32_t number_asked(Cpu &c) {
    if (!on() || ld8(kMode) != kFreeMode || c.r[31].w[0] < 0x148EC0 || c.r[31].w[0] >= 0x1490D0) return 0;
    std::uint32_t battle = 0, number = 0;
    if (!loot::kept_stage(battle, number) || battle != c.r[4].w[0]) return 0;
    number = static_cast<std::uint32_t>(std::clamp<int>(static_cast<int>(number), 0, kHardest - setting()));
    c.r[2].sd[0] = static_cast<std::int32_t>(number);
    std::fprintf(stderr, "[stage] battle %u is set up with %u\n", battle, number);
    return c.r[31].w[0] | kReturn;
}

// 0x628AD0: the box is about to be drawn. While the flames are chosen the glow of a chosen thing lies behind them
std::uint32_t flames_drawn(Cpu &c) {
    if (!g_choosing || !on() || ld32(0x628AD0) != 0x27BDFF30u) return 0;
    const std::uint32_t at = kOurs + (ld32(draw::kBuffer) & 1) * 0x100;
    Guest g(c);
    g.arg(0, at), g.arg(1, 9), g.arg(2, 1), g.call(0x132C20);
    g.arg(0, at + 16), g.call(0x153D20);
    const std::uint32_t args[] = {at + 16, 0x1F6, 0x129, 4, 0x80, 0x1A, 0x80, 0};
    for (int i = 0; i < 8; ++i) g.arg(i, args[i]);
    g.call(0x153DA0);
    g.arg(0, draw::draw_list()), g.arg(1, at), g.arg(2, 10), g.arg(3, 0), g.arg(4, 0), g.arg(5, 0), g.call(0x102DC0);
    return 0;
}

}  // namespace dw4ce::stage
