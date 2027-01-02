// SETTINGS in the pause of a battle (asked for on GitHub, 2026-12-30: to try what a setting looks like and what it costs without leaving the battle). Square in the pause menu opens it.
// It has those of our settings that count at once. How many soldiers there are, the squads, the weapons and the like are laid down while a battle is loaded, they stay in OPTION.
//
// The pause menu (0x21D4D0) asks each picture what was chosen (0x21DF90), lets its entries slide out, goes to the page of that number and lets them slide in again. A number it has no page
// for goes right through, and there ours stands: 11. Empires has the same menu (0x219230, 0x21AA40, its number for nothing chosen is 9) with other clothes: no heading, its window is the same
// piece, and what is chosen stands in a window of its own.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_loot.hpp"
#include "full_screen.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>

namespace dw4ce::pause {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u, kNumber = 11, kPauseHelp = 0x354420;
constexpr std::uint32_t kPacketRoom = 0x10000, kText = own::kLoot.at + 0x800, kEmpiresText = own::kFps.at + 0xF00;
struct Where {
    std::uint32_t pressed, repeated, over, out, sound, packets;
};
constexpr Where kXl{0x362D18, 0x362D1C, 0x58AEBC, 0x58AEC4, 0x19A800, own::kLoot.at + 0x10000},  // the packets of WEAPON INFO, which is not open then
    kEmp{0x3C86E0, 0x3C86E4, 0x6116C0, 0, 0x195850, own::kBars.at};                             // those of the life bars, there are none in the pause
const Where &where() { return draw::empires() ? kEmp : kXl; }
constexpr int kX = 40, kY = 76, kWide = 304, kRows = 11, kRowHigh = 20, kBelow = kY + kRows * kRowHigh + 18, kZ = 0xFFC0, kNearest = 0xFFFF;

struct Row {
    int is;
    const char *name;
};
using namespace graphics;
constexpr Row kList[] = {
    {resolution, "Resolution"}, {upscaling, "Upscaling"}, {vsync, "Vsync"}, {fps_unlock, "FPS Unlock"}, {fps_display, "FPS Display"}, {frame_skip, "Frame Skip"}, {full_view, "Full Screen"}, {cpu_power, "CPU Power"},
    {level_view, "View Distance"}, {troop_view, "Troop Distance"}, {steady_fog, "Steady Fog"}, {detail_distance, "Soldier Detail"}, {animation_detail, "Animation Detail"}, {scenery_detail, "Scenery Detail"}, {texture_filter, "Texture Filter"},
    {effects, "Effects"}, {fx_shadows, "Shadows"}, {fx_reach, "Shadow Distance"}, {fx_shade, "Ambient Occlusion"}, {fx_light, "Lighting"}, {fx_surfaces, "Surfaces"}, {fx_glow, "Glow"},
    {fx_sunbeams, "Sunbeams"}, {fx_lens, "Depth of Field"}, {fx_colors, "Colors"}, {fx_edges, "Anti-Aliasing"},
    {field_of_view, "Field of View"}, {camera_height, "Camera Height"}, {turn_camera, "Turn Camera"}, {turn_speed, "Turn Speed"}, {center_camera, "Center Camera"}, {attack_centering, "Attack Camera"}, {scene_bars, "Scene Bars"},
    {names_and_life, "Names and Life"}, {health_bars, "Health Bars"}, {ally_bars, "Ally Bars"}, {bars_by_distance, "Bars by Distance"}, {enemy_morale, "Morale"}, {turn_lock, "Turn Lock"}, {defeat_scenes, "Defeat Scenes"}, {horse_whistle, "Horse Whistle"}, {gate_walls, "Gate Walls"},
    {clash_bar, "Clash Bar"}, {clash_camera, "Clash Camera"}, {clash_shockwave, "Clash Shockwave"}, {charge_reward, "Charge Reward"}, {smarter_cpu, "Smarter CPU"}, {sounds_at_once, "Sounds at Once"}, {sound_distance, "Sound Distance"}, {buttons, "Buttons"},
    {skip_silent_scenes, "Skip Silent Scenes"},  // the last one: only there with the characters of Samurai Warriors
};
constexpr int kAll = static_cast<int>(std::size(kList));
int count() { return kAll - (draw::empires() ? 2 : 0) - (samurai_section() ? 0 : 1); }
const Row &row(int i) {  // Empires has neither TURN LOCK nor DEFEAT SCENES
    if (!draw::empires()) return kList[i];
    static const int without = static_cast<int>(std::find_if(std::begin(kList), std::end(kList), [](const Row &r) { return r.is == turn_lock; }) - std::begin(kList));
    return kList[i + 2 * (i >= without)];
}

bool g_open = false, g_changed = false, g_title = false, g_leaves = false;  // leaves: the page is done, its heading still on its way
int g_row = 0, g_top = 0;
const char *g_help = nullptr;

std::string value(int row) {
    const Settings &s = settings();
    const auto times = [](int n, int first = 1) { return n <= first ? std::string("Original") : std::to_string(n) + "x"; };
    const auto on = [](bool is) { return std::string(is ? "On" : "Off"); };
    switch (row) {
    case resolution: return picture_size(scale());
    case upscaling: return s.upscaling ? "FSR" : "Off";
    case vsync: return on(s.vsync);
    case fps_unlock: return s.fps <= 0 ? "Off" : s.fps >= kFpsSteps ? "No limit" : std::to_string(kFps[s.fps]);
    case frame_skip: return on(s.frame_skip);
    case full_view: return full_screen::mode(s.full) == full_screen::kWindow ? "Off" : full_screen::mode(s.full) == full_screen::kFull ? "On" : "Exclusive";
    case cpu_power: return times(s.power);
    case level_view: return times(s.level_view);
    case troop_view: return times(s.troop_view);
    case animation_detail: {
        static constexpr const char *kSteps[] = {"Lowest", "Low", "Medium", "Normal", "Full"};
        return kSteps[animation_step()];
    }
    case detail_distance: return s.detail >= 5 ? "Everywhere" : times(s.detail);
    case scenery_detail: return s.objects <= 0 ? "Original" : s.objects == 1 ? "Soft" : s.objects >= 5 ? "Everywhere" : std::to_string(s.objects) + "x";
    case texture_filter: return s.filter <= 0 ? "Original" : s.filter == 1 ? "Trilinear" : std::to_string(filter_places(s.filter)) + "x";
    case field_of_view: return std::to_string(s.fov);
    case camera_height: return s.height <= 0 ? "Original" : "+" + std::to_string(s.height);
    case turn_speed: return s.turn_speed % 100 == 0 ? std::to_string(s.turn_speed / 100) + "x" : s.turn_speed == 150 ? "1.5x" : s.turn_speed == 75 ? "0.75x" : "0.5x";
    case turn_camera: return s.turn == 2 ? "Inverted" : on(s.turn);
    case center_camera: return on(s.center);
    case attack_centering: return on(s.center_attack);
    case names_and_life: return s.names == 2 ? "Named" : on(s.names);
    case health_bars: return s.bars == 2 ? "DW2" : s.bars ? "Squad" : "Normal";
    case enemy_morale: return s.morale_row ? "DW2" : "Normal";
    case horse_whistle: return s.whistle == 2 ? "D-pad" : s.whistle ? "L3" : "Off";
    case sounds_at_once: return times(s.sounds);
    case sound_distance: return times(s.reach);
    case buttons: return s.xbox ? "Xbox" : "PS2";
    case fps_display: case ally_bars: case bars_by_distance: case steady_fog: case turn_lock: case charge_reward: case smarter_cpu: case defeat_scenes: case clash_bar: case clash_camera: case clash_shockwave: case scene_bars: case gate_walls: case skip_silent_scenes: return on(switched_on(row));
    default: break;
    }
    const int l = fx_level(row);
    if (fx_switch(row)) return on(l > 0);
    static constexpr const char *kLevel[] = {"Off", "Low", "Medium", "High"};
    return l < 0 ? "Own mix" : kLevel[std::min(l, 3)];
}

}  // namespace
// The dark window of both games: nine pieces (dw4ce_loot.cpp has it for Xtreme Legends)
void window(const Cpu &c, std::uint32_t at, int x, int y, int w, int h) {
    if (!draw::empires()) return pieces::window(c, at, x, y, w, h);
    Guest g(c);
    g.arg(0, at), g.arg(1, 9 * 13), g.arg(2, 1), g.call(0x132FD0);
    g.arg(0, at + 16), g.call(0x14FD60);
    const std::uint32_t args[] = {at + 16, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), static_cast<std::uint32_t>(kZ), static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 0x20, 0x20};
    for (int i = 0; i < 8; ++i) g.arg(i, args[i]);
    g.call(0x14FF10);
    pieces::put(c, at, 1 + 9 * 13);
}
namespace {
void sound(const Cpu &c, std::uint32_t which) {
    Guest g(c);
    g.arg(0, which), g.call(where().sound);
}
void help(const Cpu &c, const char *text, std::uint32_t which) {
    g_help = text;
    Guest g(c);
    g.arg(0, which), g.arg(1, 0xFFFE), g.arg(2, 1), g.call(0x1B0660);
    g_help = nullptr;
}
int width_of(const std::string &s) {
    int w = 0;
    for (const char ch : s) w += draw::advance(ch);
    return w;
}
// Both controllers: with two players either may have pressed START
std::uint32_t both(std::uint32_t at) { return (ld32(at) | ld32(at) >> 16) & 0xFFFF; }

bool buttons_pressed(const Cpu &c) {  // false: the page is left
    if (ld32(where().over) || (where().out && ld32(where().out))) return false;
    const int kCount = count();
    const std::uint32_t pressed = both(where().pressed), repeated = both(where().repeated);
    if (pressed & 0x1000) return sound(c, 4), false;
    if (repeated & 0x50) {
        g_row = (g_row + (repeated & 0x40 ? 1 : kCount - 1)) % kCount;
        g_top = std::clamp(g_top, std::max(0, g_row - kRows + 1), g_row);
        sound(c, 0);
    } else if (repeated & 0xA0) {
        const bool did = change(row(g_row).is, repeated & 0x20 ? 1 : -1);
        g_changed |= did, sound(c, did ? 0 : 7);
    }
    return true;
}

// The heading. The menu lets the entry the cursor was on become it; ours is spelled over that, on the same plate, with the letters of SET BODYGUARDS and WEAPON INFO, which are in the
// same picture and as large. An entry has 0x670 bytes: its packet (the plate's place at +0x88, the pictures of plate and word at +0x68 and +0x508) and at +0x660 what it does: 3 it
// becomes the heading, 4 it is, 5 it goes back
constexpr std::uint32_t kEntries = 0x5CA470, kEntry = 0x670, kDoes = 0x660, kHowMany = 0x5CCB10;  // (it lies at the depth 0xFFFE)
void title(draw::Packet &t) {
    for (std::uint32_t i = 0; i < std::min(ld32(kHowMany), 6u); ++i) {
        const std::uint32_t at = kEntries + i * kEntry;
        if (ld32(at + kDoes) - 3 > 2) continue;
        const int x = (static_cast<int>(ld16(at + 0x88)) - 0x6C00) / 16;
        draw::sprite(t, ld64(at + 0x68), {0, 0, 192, 40}, {x, 24, 192, 40}, 0x80, kNearest);
        struct Letter { int x, y, w; };
        constexpr Letter S{0, 478, 15}, E{15, 478, 13}, T{28, 478, 14}, I{121, 414, 8}, N{129, 414, 17}, G{102, 478, 16};
        int to = x + 48;
        for (const Letter &l : {S, E, T, T, I, N, G, S}) draw::sprite(t, ld64(at + 0x508), {l.x, l.y, l.w, 22}, {to, 33, l.w, 22}, 0x80, kNearest), to += l.w;
        return;
    }
    if (g_leaves) g_title = g_leaves = false;
}

}  // namespace

// 0x21DF90: what was chosen in the menu of the pause (a0: 1) or of the briefing
std::uint32_t asked(Cpu &c) {
    if (c.r[4].w[0] != 1 || !(both(where().pressed) & 0x8000)) return 0;
    sound(c, 3), g_title = true, g_leaves = false;
    c.r[2].sd[0] = kNumber;
    return c.r[31].w[0] | kReturn;
}

// 0x21D750, s0 what was chosen: its entries are gone, now its page. Ours goes round here, a picture each time (0x21D330)
std::uint32_t page(Cpu &c) {
    if (c.r[16].w[0] != kNumber) return 0;
    if (!g_open) {
        g_open = true, g_changed = false;
        help(c, settings().xbox ? "\x1bMGSelect  \x1bMFChange  \x1bMBBack" : "\x1bMGSelect  \x1bMFChange  \x1bMBBack", 0);
    } else if (!buttons_pressed(c)) {
        g_open = false, g_leaves = true;
        if (g_changed) graphics::save();
        return 0;
    }
    c.r[31].sd[0] = static_cast<std::int32_t>(ENTER(0x21D750));
    return ENTER(0x21D330);
}

// 0x1ADF30: the last a page draws
bool drawn(const Cpu &c) {
    if (!g_title) return false;
    using namespace draw;
    const std::uint32_t mine = where().packets + (ld32(kBuffer) & 1) * kPacketRoom;
    Packet h(mine);
    if (!draw::empires()) title(h);
    if (h.at > h.start + 16) pieces::put(c, h.start, h.close());
    if (!g_open) return true;
    window(c, mine + 0x800, kX, kY, kWide, kRows * kRowHigh + 12);
    window(c, mine + 0x1000, kX, kBelow, kWide, 54);
    if (draw::empires()) window(c, mine + 0x1800, kX + 4, kY + 5 + (g_row - g_top) * kRowHigh, kWide - 8, kRowHigh + 1);
    else pieces::glow(c, mine + 0x1800, kX + 4, kY + 5 + (g_row - g_top) * kRowHigh, kWide - 8, kRowHigh, 0x80);
    Packet t(mine + 0x2000);  // the last, it is long: each letter has 144 bytes
    constexpr std::uint32_t kPlain = 0x808080, kGold = 0x40A0C0, kGrey = 0x505050;
    for (int i = 0; i < kRows; ++i) {
        const Row &r = row(g_top + i);
        const int y = kY + 6 + i * kRowHigh;
        const bool dead = off(r.is);
        const std::string v = value(r.is);
        text(t, r.name, kX + 14, y, 200, 0x80, kZ, dead ? kGrey : g_top + i == g_row ? 0xE0E0E0u : kPlain);
        text(t, v, kX + kWide - 24 - width_of(v), y, 1000, 0x80, kZ, dead ? kGrey : kGold);
    }
    // the box is a little narrower than that of the options: a line that is too long for it gets narrower letters here, and never goes on below the box
    const std::string said = description(row(g_row).is);
    for (std::size_t at = 0, down = 0; at < said.size(); down += 20) {
        const std::size_t end = std::min(said.find('\n', at), said.size());
        draw::line(t, said.substr(at, end - at), kX + 14, kBelow + 7 + static_cast<int>(down), kWide - 24, 0x80, kZ);
        at = end + 1;
    }
    if (t.at > mine + kPacketRoom) std::fprintf(stderr, "[pause] no room: %u\n", t.at - mine);
    pieces::put(c, t.start, t.close());
    return true;
}

// 0x1B068C: the line of buttons, its text in a3. In the menu of the pause Square is said as well
bool help_text(Cpu &c) {
    std::string text;
    if (g_help) {
        text = g_help;
    } else if (c.r[7].w[0] == kPauseHelp) {
        text = "\x1bMDSettings  ";
        for (std::uint32_t i = 0; ld8(kPauseHelp + i); ++i) text += static_cast<char>(ld8(kPauseHelp + i));
    } else {
        return false;
    }
    for (std::uint32_t i = 0; i <= text.size(); ++i) st8(kText + i, i < text.size() ? static_cast<std::uint8_t>(text[i]) : 0);
    c.r[7].sd[0] = kText;
    return true;
}
// ---------------------------------------------------------------- Empires
// The line of buttons is one of a table of texts (0x37AE30) there; that of the pause (4) gets Square with it, once
std::uint32_t asked_empires(Cpu &c) {  // 0x21AA40
    if (c.r[4].w[0] != 1) return 0;
    constexpr std::uint32_t kLine = 0x37AE30 + 4 * 4, kSetHint = 0x1AE710;
    if (const std::uint32_t was = ld32(kLine); was != kEmpiresText) {
        std::string text = "\x1bMDSettings  ";
        for (std::uint32_t i = 0; ld8(was + i) && text.size() < 0xF0; ++i) text += static_cast<char>(ld8(was + i));
        for (std::uint32_t i = 0; i <= text.size(); ++i) st8(kEmpiresText + i, i < text.size() ? static_cast<std::uint8_t>(text[i]) : 0);
        st32(kLine, kEmpiresText);
        Guest g(c);
        g.arg(0, 4), g.arg(1, 0xFFFE), g.arg(2, 0), g.call(kSetHint);
    }
    if (!(both(where().pressed) & 0x8000)) return 0;
    sound(c, 3), g_title = true, g_leaves = false;
    c.r[2].sd[0] = kNumber;
    return c.r[31].w[0] | kReturn;
}
std::uint32_t page_empires(Cpu &c) {  // 0x2194B4, as `page`
    if (c.r[16].w[0] != kNumber) return 0;
    if (!g_open) {
        bars::look();
        g_open = true, g_changed = false, g_row = std::min(g_row, count() - 1), g_top = std::clamp(g_top, std::max(0, g_row - kRows + 1), g_row);
        Guest g(c);
        g.arg(0, 0x12), g.arg(1, 0xFFFE), g.arg(2, 0), g.call(0x1AE710);  // "Select Change Back", the game's own
    } else if (!buttons_pressed(c)) {
        g_open = g_title = false;
        if (g_changed) graphics::save();
        return 0;
    }
    c.r[31].sd[0] = static_cast<std::int32_t>(kEmpiresPage);
    return kEmpiresPicture;
}
std::uint32_t drawn_empires(Cpu &c) { return drawn(c), 0; }  // 0x1ABAB0
void forget() { g_open = g_title = g_leaves = false; }

}  // namespace dw4ce::pause
