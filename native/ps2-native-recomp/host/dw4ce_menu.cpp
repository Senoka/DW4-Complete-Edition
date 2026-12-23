// The GRAPHICS page of the game's Option menu.
//
// The Option menu is the overlay OVL_OPT.BIN (0x61A800). It gets one more row, GRAPHICS, below SCREEN ADJUST: state 11 of the menu. The
// page itself is the game's own SETTINGS page (0x62C320) with other rows: its fades, sword, title bar, glow and help line are the game's
// code; the hooks here give it our rows, our input and our pictures. The lettering is native/mods/build_menu.py's, made from the menu's
// own pictures and loaded with the program at 0x05000000. Without it (another program) the menu stays the original one.
//
// The menu's SETTINGS page stays the game's own and gets three rows more below EVENTS, ORIGINAL GAME, SQUAD SIZE and MASS BATTLES; its SOUND page
// (0x62E000) gets one, SOUNDS AT ONCE, below the volume of the sound effects.
//
// ORIGINAL GAME is one switch that stands on two pages. While it is on settings() are the original game's numbers and the rows that would change them
// are grey; what the player had set stays in chosen() and in the file, and counts again when it is switched off.
//
// What the rows mean and say (namespace graphics) is the same in Empires, whose page is in dw4ce_empires_menu.cpp.

#include "dw4ce.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace dw4ce {

using namespace ps2;

// ---------------------------------------------------------------- the settings file
namespace {
std::string g_file;
constexpr int kTroops[] = {24, 32, 48, 64, 96, 128, 192, 256, 320, 384};
constexpr int kSquads[] = {0, 10, 20};
// Battles that are larger than the original's need more sounds at once than it can play: they go up together, and SOUNDS AT ONCE can still be set back
bool larger(const Settings &s) { return s.troops > 24 || s.squad > 0; }
// And with more than the original's to work out its processor is too slow, so CPU POWER goes up as well
bool heavier(const Settings &s) { return larger(s) || s.level_view > 1 || s.troop_view > 1; }
constexpr int kMorePower = 3;
}

namespace graphics {

static bool settings_held() { return chosen().original; }

int troop_step() {
    int best = 0;
    for (int i = 0; i < static_cast<int>(std::size(kTroops)); ++i)
        if (kTroops[i] <= settings().troops) best = i;
    return best;
}
int troop_steps() { return static_cast<int>(std::size(kTroops)); }
int fov_steps() { return (kFovMost - kFov) / kFovStep + 1; }
int fov_step() { return (settings().fov - kFov) / kFovStep; }
bool wide() { return widescreen_wanted() && !settings_held(); }
bool off(int row) { return settings_held() && row != original_game && row != resolution; }
int squad_step() { return settings().squad <= 0 ? 0 : settings().squad < 20 ? 1 : 2; }
int scale() { return static_cast<int>(video_scale()); }

void save() {
    const Settings &s = chosen();
    std::fprintf(stderr, "[graphics] %sview distance %d, troop distance %d, soldiers %d, squad size %d, mass battles %s, CPU power %d, resolution %d, %s, field of view %d, camera height %d, sounds at once %d\n",
                 s.original ? "ORIGINAL GAME is on; kept for later: " : "", s.level_view, s.troop_view, s.troops, s.squad, s.crowded ? "on" : "off", s.power, scale(), widescreen_wanted() ? "16:9" : "4:3", s.fov, s.height, s.sounds);
    if (g_file.empty()) return;
    std::FILE *f = os::open(g_file, "w");
    if (!f) {
        std::fprintf(stderr, "[graphics] cannot write %s\n", g_file.c_str());
        return;
    }
    std::fprintf(f, "# What the GRAPHICS page of the Option menu holds. The game writes this file when a page is left; the resolution and 16:9 are in keys.ini.\n"
                    "# 1: the game as it came on the disc. The other numbers then wait until this is 0 again.\noriginal_game = %d\n"
                    "view_distance = %d\ntroop_distance = %d\nsoldiers = %d\nfield_of_view = %d\n# How far the camera behind the player is raised, 0 to 3.\ncamera_height = %d\ncpu_power = %d\n"
                    "# From the SETTINGS page: people in a squad (0: 4 to 6 as in the original), and whether every squad joins the fight at once.\nsquad_size = %d\nmass_battles = %d\n"
                    "# From the SOUND page: how many times the original's sounds may play at once.\nsounds_at_once = %d\n",
                 s.original ? 1 : 0, s.level_view, s.troop_view, s.troops, s.fov, s.height, s.power, s.squad, s.crowded ? 1 : 0, s.sounds);
    std::fclose(f);
}

static std::string times(int n) { return n <= 1 ? std::string("As far as in the original.") : std::to_string(n) + " times the original."; }

static std::string about(int row);
std::string description(int row) {
    if (!off(row)) return about(row);
    return row == defaults ? std::string("ORIGINAL GAME is on.\nYour own settings are kept.") : about(row).substr(0, about(row).find('\n')) + "\nOff while ORIGINAL GAME is on.";
}
static std::string about(int row) {
    const Settings &s = settings();
    switch (row) {
    case original_game: return chosen().original ? "The game as it was.\nYour own settings are kept." : "Plays the game as it was,\nwithout the new settings.";
    case level_view: return "How far you can see.\n" + times(s.level_view);
    case troop_view: return "How far away soldiers appear.\n" + times(s.troop_view);
    case soldiers: return "Soldiers on screen at once.\n" + (s.troops <= 24 ? std::string("Up to 24, the original number.") : "Up to " + std::to_string(s.troops) + ", originally 24.");
    case squad_size: return "Soldiers in each squad.\n" + (s.squad <= 0 ? std::string("4 to 6, as in the original.") : std::to_string(s.squad) + ", originally 4 to 6.");
    case mass_battles: return off(row) ? "All squads fight at once." : s.crowded ? "Every squad joins the fight at once." : "Squads wait behind the front line, as in the original.";
    case resolution: return "Sharpness of the picture.\n" + (scale() <= 1 ? std::string("As in the original.") : std::to_string(scale()) + " times the original.");
    case aspect: return wide() ? "Shape of the picture.\nWide: you see more at the sides." : "Shape of the picture.\nAs in the original.";
    case field_of_view: return "How wide the view is in battle.\n" + (s.fov <= kFov ? std::string("45 degrees, as in the original.") : std::to_string(s.fov) + " degrees, originally 45.");
    case camera_height: return "How high the camera is in battle.\n" + (s.height <= 0 ? std::string("As in the original.") : s.height == 1 ? "A little higher." : s.height == 2 ? "Higher." : "Highest.");
    case cpu_power: return "How much of your PC the game uses.\n" + (s.power <= 1 ? std::string("As in the original.") : std::to_string(s.power) + " times the original.");
    default: return "Sets this page as in the original game.";
    }
}

bool change(int row, int step) {
    if (off(row)) return false;
    Settings &s = chosen();
    const Settings before = s;
    const int before_scale = scale();
    const bool was = larger(s), was_heavier = heavier(s), was_wide = wide();
    switch (row) {
    case original_game: s.original = !s.original, hold_widescreen(s.original); break;
    case level_view: s.level_view = std::clamp(s.level_view + step, 1, 5); break;
    case troop_view: s.troop_view = std::clamp(s.troop_view + step, 1, 5); break;
    case soldiers: s.troops = kTroops[std::clamp(troop_step() + step, 0, static_cast<int>(std::size(kTroops)) - 1)]; break;
    case squad_size: s.squad = kSquads[(squad_step() + step + 3) % 3]; break;
    case mass_battles: s.crowded = !s.crowded; break;
    case resolution: set_video_scale(static_cast<std::uint32_t>(std::clamp(scale() + step, 1, 4))); break;
    case aspect: set_widescreen(!wide()); break;
    case field_of_view: s.fov = std::clamp(s.fov + step * kFovStep, kFov, kFovMost); break;
    case camera_height: s.height = std::clamp(s.height + step, 0, kHeights); break;
    case cpu_power: s.power = std::clamp(s.power + step, 1, 4); break;
    case sounds_at_once: s.sounds = std::clamp(s.sounds + step, 1, kMostSounds); break;
    default: break;
    }
    if (!was && larger(s) && s.sounds == 1) s.sounds = kMostSounds;
    if (!was_heavier && heavier(s)) s.power = std::max(s.power, kMorePower);
    return before != s || before_scale != scale() || was_wide != wide();
}

bool set_defaults() {
    if (off(defaults)) return false;
    Settings &s = chosen();
    const Settings first;
    s.level_view = first.level_view, s.troop_view = first.troop_view, s.troops = first.troops, s.power = heavier(s) ? kMorePower : first.power, s.fov = first.fov, s.height = first.height;
    set_video_scale(1);
    set_widescreen(false);
    return true;
}
void set_battle_defaults() {
    if (!settings_held()) chosen().squad = Settings{}.squad, chosen().crowded = Settings{}.crowded;
}
void set_sound_defaults() {
    if (!settings_held()) chosen().sounds = Settings{}.sounds;
}

}  // namespace graphics

namespace {

// ---------------------------------------------------------------- what is where
constexpr std::uint32_t kMenu = 0x05000000, kMenuRoom = 0x80000, kMagic = 0x4D344544;  // build_menu.py's block, the moves of the officers behind it; its header:
constexpr std::uint32_t kListPixels = kMenu + 0x08, kTitlePixels = kMenu + 0x0C, kPagePixels = kMenu + 0x10, kPageClut = kMenu + 0x14;
constexpr std::uint32_t kListHeight = kMenu + 0x18, kPageHeight = kMenu + 0x1C, kListEnd = kMenu + 0x20, kEnds = kMenu + 0x24;

constexpr std::uint32_t kOpen = 0x05F00000, kRows = 0x05F00004, kRow = 0x05F00008;  // which page is open; rows of the list; row of the page
constexpr std::uint32_t kGraphicsPage = 1, kSettingsPage = 2;
constexpr std::uint32_t kUploads = 0x05F10000, kPackets = 0x05F20000, kPacketRoom = 0x8000;

constexpr std::uint32_t kWork = 0x363198;                                    // pointer to the Option menu's work area; in it:
constexpr std::uint32_t kTex0 = 0x47A0, kUpload = 0x49A0, kUploadSize = 0x140;  // of each picture: TEX0, and what sends it to video memory
constexpr std::uint32_t kList = 0x4610, kListRow = 0x98FC, kFade = 0x9870;
constexpr std::uint32_t kPressed = 0x362D18, kRepeated = 0x362D1C;  // buttons of player 1

constexpr std::uint32_t kState = 11, kScreenAdjust = 3;  // our state number in the menu, and the one our row stands below
constexpr int kLabelRow = 30, kCell = 96, kCellRow = 32, kPageRows = 10, kPageLabels = 13, kPageTbp = 0x2580;  // the last three labels are other pages'
enum Word { normal, large, huge, no, yes, narrow_picture, wide_picture };  // the words of the choices

static_assert(kPageRows == graphics::kRowCount);
using namespace graphics;
using namespace draw;

constexpr int kLabelY[kPageRows] = {86, 113, 140, 167, 194, 221, 248, 275, 302, 360};
static_assert(squad_size == kPageRows && sounds_at_once == kPageLabels - 1);

// The Settings page: the game's rows are DIFFICULTY, EVENTS and DEFAULT, ours the three before the last
enum SettingsRow { difficulty, events, our_original_game, our_squad_size, our_mass_battles, settings_default };
constexpr int kSettingsRows = 6, kSettingsY[kSettingsRows] = {88, 158, 193, 228, 263, 333}, kChoiceX[3] = {285, 370, 455}, kSquadX[3] = {285, 377, 464};
constexpr std::uint32_t kSettingsRow = 0xB320, kSettingsLabels = 0x630DB8, kSettingsLines = 0x630DC8, kDefaultPlace = 252 + 105;
bool ours(std::uint32_t row) { return row >= our_original_game && row <= our_mass_battles; }
int setting_of(std::uint32_t row) { return row == our_original_game ? original_game : row == our_squad_size ? squad_size : mass_battles; }
std::uint32_t grey(int row, std::uint32_t alpha) { return off(row) ? alpha * 3 / 10 : alpha; }

// A state saved by an older build brings that build's lettering along, which has other rows: the file's is put back
void renew_lettering() {
    constexpr std::uint32_t kVersion = 6;  // build_menu.py's
    static bool tried = false;
    if (tried || ld32(kMenu) != kMagic || ld32(kMenu + 4) == kVersion) return;
    std::FILE *f = os::open(g_options.game_dir + "/menu.bin", "rb");
    std::vector<std::uint8_t> data(kMenuRoom);
    const std::size_t n = f ? std::fread(data.data(), 1, data.size(), f) : 0;
    if (f) std::fclose(f);
    data.resize(n & ~std::size_t{3});
    std::uint32_t version = 0;
    if (data.size() > 8) std::memcpy(&version, data.data() + 4, 4);
    if (version != kVersion) {
        tried = true;
        std::fprintf(stderr, "[graphics] no menu.bin of version %u in %s\n", kVersion, g_options.game_dir.c_str());
        return;
    }
    for (std::uint32_t i = 0; i < 12; i += 4) st32(kOpen + i, ld32(kMenu + 0x4F000 + i));  // where it had what is open, which the new lettering lies over
    for (std::size_t i = 0; i < data.size(); i += 4) {
        std::uint32_t v;
        std::memcpy(&v, data.data() + i, 4);
        st32(kMenu + static_cast<std::uint32_t>(i), v);
    }
    std::fprintf(stderr, "[graphics] the loaded state is from an older build: its menu lettering was renewed\n");
}

bool ready() { return ld32(0x6312C0) == 0x6263C0u && ld32(0x62C320) == 0x27BDFF80u && ld32(kMenu) == kMagic; }
bool page() { return ready() && ld32(kOpen) == kGraphicsPage; }
bool settings_page() { return ready() && ld32(kOpen) == kSettingsPage; }
void set(Cpu &c, int reg, std::uint32_t value) { c.r[reg].sd[0] = static_cast<std::int32_t>(value); }

// ---------------------------------------------------------------- drawing
// A copy of one of the menu's upload blocks that sends another picture
std::uint32_t own_upload(int slot, int like, std::uint32_t pixels, std::uint32_t width, std::uint32_t height, bool bytes, std::uint32_t clut = 0, int tbp = -1) {
    const std::uint32_t to = kUploads + slot * kUploadSize, from = ld32(kWork) + kUpload + like * kUploadSize;
    for (std::uint32_t i = 0; i < kUploadSize; i += 8) st64(to + i, ld64(from + i));
    const std::uint32_t quads = width * height / (bytes ? 16u : 32u);
    if (tbp >= 0) st32(to + 0x24, (ld32(to + 0x24) & ~0x3FFFu) | static_cast<std::uint32_t>(tbp));
    st32(to + 0x40, width), st32(to + 0x44, height);
    st32(to + 0x60, (ld32(to + 0x60) & ~0x7FFFu) | quads);
    st32(to + 0x120, pixels), st32(to + 0x124, quads);
    if (clut) st32(to + 0x130, clut);
    return to;
}

std::uint64_t tex0_of(int picture) { return ld64(ld32(kWork) + kTex0 + picture * 8); }

// The line under a row, from one the game made for the row at `from_y`
void underline(Packet &p, std::uint32_t like, int from_y, int y, std::uint32_t alpha) {
    const std::uint32_t to = p.at, move = screen_y(y) - screen_y(from_y);
    for (std::uint32_t i = 0; i < 0x270; i += 8) st64(to + i, ld64(like + i));
    for (std::uint32_t part = 0; part < 3; ++part)
        for (std::uint32_t corner = 0; corner < 4; ++corner) {
            const std::uint32_t at = to + part * 0xD0 + 0x68 + corner * 0x18;
            if (ld8(at + 3)) st8(at + 3, static_cast<std::uint8_t>(alpha));
            st16(at + 0x12, static_cast<std::uint16_t>(ld16(at + 0x12) + move));
        }
    p.at += 0x270;
}

void panel(Packet &p, Box b, std::uint32_t alpha) {
    const std::uint64_t t = tex0_of(8);
    const int xs[] = {b.x, b.x + 8, b.x + b.w - 8, b.x + b.w}, ys[] = {b.y, b.y + 8, b.y + b.h - 8, b.y + b.h}, us[] = {0, 8, 24, 32};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            sprite(p, t, {us[c], us[r], us[c + 1] - us[c], us[r + 1] - us[r]}, {xs[c], ys[r], xs[c + 1] - xs[c], ys[r + 1] - ys[r]}, alpha, 2, r == 1 || c == 1);
}

// The lettering, and the texture it is then
std::uint64_t send_letters() {
    upload(own_upload(0, 47, ld32(kPagePixels), 256, ld32(kPageHeight), true, ld32(kPageClut), kPageTbp));
    return (tex0_of(47) & ~0x3FFFull) | kPageTbp;
}

// A bar like that of a volume in the row at `y`, step 1 to steps
void bar(Packet &p, int y, int step, int steps, std::uint32_t alpha) {
    const int width = (15 * step + steps / 2) / steps * 14 + 23;
    sprite(p, tex0_of(2), {0, 0, 256, 24}, {294, y + 4, 256, 24}, alpha);
    sprite(p, tex0_of(3), {0, 0, width, 24}, {294, y + 4, width, 24}, alpha, 3);
}

// One of the words of a choice, at the left end of its cell
void word(Packet &p, std::uint64_t letters, int x, int y, Word which, bool chosen, std::uint32_t alpha) {
    sprite(p, letters, {chosen ? kCell : 0, kPageLabels * kLabelRow + which * kCellRow, kCell, kCellRow}, {x, y, kCell, kCellRow}, alpha);
}
void on_or_off(Packet &p, std::uint64_t letters, int y, bool is_on, std::uint32_t alpha) {
    word(p, letters, kChoiceX[0], y, yes, is_on, alpha), word(p, letters, kChoiceX[1], y, no, !is_on, alpha);
}
void said(Packet &p, int row, std::uint32_t alpha) {
    panel(p, {299, 332, 314, 54}, alpha);
    text(p, description(row), 309, 338, 298, alpha);
}

void draw_page() {
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade), row = ld32(kRow);
    const std::uint32_t lines = w + 0x9900 + buffer * 0x910 + 0x1C0;  // the line under the first row of the Settings page (label at 88)
    const Settings &s = settings();

    const std::uint64_t letters = send_letters();
    Packet a(kPackets + buffer * kPacketRoom);
    for (int i = 0; i < kPageRows; ++i) sprite(a, letters, {0, i * kLabelRow, 256, kLabelRow}, {74, kLabelY[i], 256, kLabelRow}, grey(i, alpha));
    for (int i = 0; i < kPageRows; ++i) underline(a, lines, 88, kLabelY[i], alpha);
    on_or_off(a, letters, kLabelY[original_game], chosen().original, alpha);
    word(a, letters, kChoiceX[0], kLabelY[aspect], narrow_picture, !wide(), grey(aspect, alpha)), word(a, letters, kChoiceX[1], kLabelY[aspect], wide_picture, wide(), grey(aspect, alpha));
    std::uint32_t quads = a.close();
    link(a.start, quads);

    for (const int picture : {8, 2, 3}) upload(w + kUpload + picture * kUploadSize);
    Packet b((a.at + 0x3F) & ~0x3Fu);
    const auto bar_of = [&](int r, int step, int steps) { bar(b, kLabelY[r], step, steps, grey(r, alpha)); };
    bar_of(level_view, s.level_view, 5), bar_of(troop_view, s.troop_view, 5), bar_of(soldiers, troop_step() + 1, troop_steps());
    bar_of(resolution, scale(), 4), bar_of(field_of_view, fov_step() + 1, fov_steps()), bar_of(camera_height, s.height + 1, kHeights + 1), bar_of(cpu_power, s.power, 4);
    said(b, static_cast<int>(row), alpha);
    quads = b.close();
    link(b.start, quads);
}

// Our rows of the Settings page, and what they say in place of the picture beside the rows
void draw_settings() {
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade), row = ld32(kRow);
    const std::uint32_t lines = w + 0x9900 + buffer * 0x910 + 0x1C0;
    const std::uint64_t letters = send_letters();
    Packet a(kPackets + buffer * kPacketRoom);
    for (const std::uint32_t r : {our_original_game, our_squad_size, our_mass_battles}) {
        sprite(a, letters, {0, setting_of(r) * kLabelRow, 256, kLabelRow}, {74, kSettingsY[r], 256, kLabelRow}, grey(setting_of(r), alpha));
        underline(a, lines, kSettingsY[0], kSettingsY[r], alpha);
    }
    for (int i = 0; i < 3; ++i) word(a, letters, kSquadX[i], kSettingsY[our_squad_size], static_cast<Word>(normal + i), squad_step() == i, grey(squad_size, alpha));
    on_or_off(a, letters, kSettingsY[our_original_game], chosen().original, alpha);
    on_or_off(a, letters, kSettingsY[our_mass_battles], settings().crowded, grey(mass_battles, alpha));
    std::uint32_t quads = a.close();
    link(a.start, quads);
    if (!ours(row)) return;
    upload(w + kUpload + 8 * kUploadSize);
    Packet b((a.at + 0x3F) & ~0x3Fu);
    said(b, setting_of(row), alpha);
    quads = b.close();
    link(b.start, quads);
}

}  // namespace

// ---------------------------------------------------------------- the hooks (their addresses are in dw4ce.cpp)
namespace menu {

// The list of the Option menu has just been filled with the states of its rows, 9 at most, and their number behind them
std::uint32_t rows_made(Cpu &) {
    if (!ready()) return 0;
    const std::uint32_t list = ld32(kWork) + kList;
    std::uint32_t n = ld32(list + 0x24), at = 0;
    if (n == 0 || n > 9) return 0;
    while (at < n && ld32(list + at * 4) != kScreenAdjust) ++at;
    if (at == n) return 0;
    for (std::uint32_t i = n; i > at + 1; --i) st32(list + i * 4, ld32(list + (i - 1) * 4));
    st32(list + (at + 1) * 4, kState);
    if (++n <= 9) st32(list + 0x24, n);  // with ten rows the tenth has this place and `row_count` knows the number
    st32(kRows, n);
    st32(kOpen, 0);
    return 0;
}

namespace {
void row_count(Cpu &c, int reg) {
    if (ready() && ld32(kRows) == 10) set(c, reg, 10);
}
}
std::uint32_t row_count_v0(Cpu &c) { return row_count(c, 2), 0; }
std::uint32_t row_count_a1(Cpu &c) { return row_count(c, 5), 0; }
std::uint32_t row_search(Cpu &c) {
    if (ready() && ld32(kRows) == 10) set(c, 3, c.r[5].sd[0] < 10);
    return 0;
}

// The labels of the list are about to be sent to video memory: ours have one more. jal 0x1330D0, its delay slot does a1 = v0 + at
std::uint32_t list_labels(Cpu &c) {
    if (ready() && ld32(kRows)) set(c, 1, own_upload(1, 50, ld32(kListPixels), 280, ld32(kListHeight), false) - c.r[2].w[0]);
    return 0;
}

// The list's nine labels are in the drawing list: the tenth, when there is one
std::uint32_t list_tenth(Cpu &) {
    if (!ready() || ld32(kRows) != 10) return 0;
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade);
    Packet p(kPackets + buffer * kPacketRoom);
    sprite(p, tex0_of(50), {0, static_cast<int>(ld32(w + kList + 9 * 4)) * kLabelRow, 232, kLabelRow}, {74, 88 + 9 * kLabelRow, 232, kLabelRow}, alpha);
    underline(p, w + 0xEE0 + buffer * 0x1B10 + 0x520 + 8 * 0x270, 88 + 8 * kLabelRow, 88 + 9 * kLabelRow, alpha);
    const std::uint32_t quads = p.close();
    link(p.start, quads);
    return 0;
}

// The glow behind the chosen row. jal 0x153DA0(packet, x, y, z, width, ...), its delay slot does t0 = v0 + 0x64
std::uint32_t list_glow(Cpu &c) {
    if (!ready() || !ld32(kRows)) return 0;
    const std::uint32_t w = ld32(kWork), row = ld32(w + kListRow);
    if (row == 9) set(c, 6, 88 + 9 * kLabelRow);
    if (row < 10 && ld32(w + kList + row * 4) == kState) set(c, 2, ld32(kListEnd) + 7);
    return 0;
}

// A row of the list was chosen, v0 its state: ours is the Settings page, dressed up
std::uint32_t chosen(Cpu &c) {
    if (!ready()) return 0;
    const std::uint32_t state = c.r[2].w[0];
    st32(kOpen, state == kState ? kGraphicsPage : state == 0 ? kSettingsPage : 0);
    if (state == kState) set(c, 2, 0);
    if (state == kState || state == 0) {
        st32(kRow, 0);
        for (const std::uint32_t table : {kSettingsLabels, kSettingsLines}) st32(table + 2 * 4, kDefaultPlace);  // DEFAULT, below our rows
    }
    return 0;
}

// The page's title: jal 0x1330D0 with a1 the block of the titles
std::uint32_t title(Cpu &c) {
    if (page()) set(c, 5, own_upload(2, 47, ld32(kTitlePixels), 240, 624, true));
    return 0;
}

namespace {
std::uint32_t with_sound(Cpu &c, int sound) {
    if (sound < 0) return 0x62C534;
    set(c, 4, static_cast<std::uint32_t>(sound));
    set(c, 31, 0x62C534);
    return 0x19A800;
}
// The Settings page itself: its own rows do what they did, but which row is the next is ours to say
std::uint32_t settings_input(Cpu &c) {
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated);
    std::uint32_t row = ld32(kRow) % kSettingsRows;
    if (pressed & 0x1000) return save(), 0;
    if (pressed & 0x4000) {
        if (row == settings_default) set_battle_defaults();
        return ours(row) ? 0x62C534 : 0;
    }
    if (repeated & 0x50) {
        row = (row + (repeated & 0x40 ? 1 : kSettingsRows - 1)) % kSettingsRows;
        st32(kRow, row);
        st32(ld32(kWork) + kSettingsRow, row == settings_default ? 2 : row == difficulty ? 0 : 1);
        Guest g(c);
        g.arg(0, row == settings_default ? 0x1D : 0x1E), g.arg(1, 0x10), g.arg(2, 1), g.call(0x1B0660);  // the line at the foot of the picture
        return with_sound(c, 0);
    }
    if (!ours(row)) return 0;
    return with_sound(c, (repeated & 0xA0) && change(setting_of(row), repeated & 0x20 ? 1 : -1) ? 0 : -1);
}
}

// The Settings page looks at the buttons. A sound is the game's 0x19A800, which returns to where the page's loop goes on (0x62C534).
std::uint32_t input(Cpu &c) {
    if (settings_page()) return settings_input(c);
    if (!page()) return 0;
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated);
    int row = static_cast<int>(ld32(kRow)) % kPageRows, sound = -1;
    if (pressed & 0x4000) {
        if (row == defaults && set_defaults()) sound = 3;
    } else if (pressed & 0x1000) {
        save();
        return 0;  // the page's own way out
    } else if (repeated & 0x50) {
        row = (row + (repeated & 0x40 ? 1 : kPageRows - 1)) % kPageRows;
        st32(kRow, static_cast<std::uint32_t>(row));
        sound = 0;
    } else if (repeated & 0xA0) {
        if (change(row, repeated & 0x20 ? 1 : -1)) sound = 0;
    }
    return with_sound(c, sound);
}

// jal 0x153DA0 as in list_glow
std::uint32_t glow(Cpu &c) {
    if (settings_page()) {
        const std::uint32_t row = ld32(kRow) % kSettingsRows;
        set(c, 6, static_cast<std::uint32_t>(kSettingsY[row]));
        if (ours(row)) set(c, 2, ld32(kEnds + static_cast<std::uint32_t>(setting_of(row)) * 4) + 7);
        return 0;
    }
    if (!page()) return 0;
    const std::uint32_t row = ld32(kRow) % kPageRows;
    set(c, 6, static_cast<std::uint32_t>(kLabelY[row]));
    set(c, 2, ld32(kEnds + row * 4) + 7);
    return 0;
}

// The picture beside the list, a0 the state of the chosen row: ours is that of SCREEN ADJUST. That of SETTINGS stands below our rows there.
// Where each stands is a list on the stack
std::uint32_t icon(Cpu &c) {
    if (!ready()) return 0;
    if (c.r[4].w[0] == kState) set(c, 4, kScreenAdjust);
    if (c.r[4].w[0] == 0) st32(c.r[29].w[0] + 0x90, 192 + 78);
    return 0;
}

// The Settings page is about to draw the picture beside its rows and the rows. On the Graphics page ours instead (no picture, like the Sound
// page), and on to the end of the function
std::uint32_t draw(Cpu &) {
    if (settings_page()) {
        draw_settings();
        return ours(ld32(kRow)) ? 0x62CA8C : 0;
    }
    if (!page()) return 0;
    draw_page();
    return 0x62CC08;
}

}  // namespace menu

// ---------------------------------------------------------------- the Sound page
//
// The page (0x62E000) has five rows: the kind of sound, two volumes, the sound test and DEFAULT. Which of them stands in which row is in the menu's
// work area, their number behind it; where the rows are is in small tables of the overlay. Ours is number 5 and stands in the fourth row; the sound
// test with all that belongs to it moves down by one.
namespace sound_page {
namespace {
constexpr std::uint32_t kOrder = 0x18A60, kSoundRow = 0x1FA7C, kLabels = 0x11440, kLabelsSize = 0xF10, kFirstLine = 0x2E0;
constexpr std::uint32_t kLabelRows = 0x630EB0, kLineRows = 0x630ED0;       // where the five labels and the lines below them are
constexpr std::uint32_t kLowered = 0x05F30000, kLoweredRoom = 0x7000;      // the sound test's packets, moved
constexpr std::uint32_t kOurs = 5, kOurRow = 3, kRowsNow = 6, kTestQuads = 0x289;
constexpr int kFirstY = 86, kOurY = 176;
constexpr std::uint32_t kTestRow = 200, kGlowY[kRowsNow] = {88, 118, 148, 178, 208, 362};
bool here() { return ready() && ld32(kMenu + 4) >= 6 && ld32(0x62E000) == 0x27BDFF50u; }
bool on_ours() {
    const std::uint32_t w = ld32(kWork);
    return here() && ld32(w + kSoundRow) == kOurRow && ld32(w + kOrder + kOurRow * 4) == kOurs;
}
}

// The page is about to be made: the sound test's row is one lower
std::uint32_t opens(Cpu &) {
    if (!here()) return 0;
    for (const std::uint32_t table : {kLabelRows, kLineRows}) st32(table + 3 * 4, kTestRow + kLabelRow);
    return 0;
}

// It is made: our row comes in between. The number of rows behind the list is only read to look for the first three
std::uint32_t opened(Cpu &) {
    if (!here()) return 0;
    const std::uint32_t order = ld32(kWork) + kOrder;
    st32(order + 12, kOurs), st32(order + 16, 3), st32(order + 20, 4);
    return 0;
}

// Down is (row + 1) % 5 and up (row + 4) % 5, with a0 the sum and v1 the number of rows
std::uint32_t down(Cpu &c) {
    if (here()) set(c, 3, kRowsNow);
    return 0;
}
std::uint32_t up(Cpu &c) {
    if (here()) set(c, 4, c.r[4].w[0] + 1), set(c, 3, kRowsNow);
    return 0;
}

std::uint32_t defaults(Cpu &) {
    if (here()) set_sound_defaults();
    return 0;
}

// The row that is chosen looks at left and right; for a row it does not know the page then does nothing
std::uint32_t input(Cpu &c) {
    if (!on_ours()) return 0;
    const std::uint32_t repeated = ld32(kRepeated);
    if ((repeated & 0xA0) && change(sounds_at_once, repeated & 0x20 ? 1 : -1)) {
        Guest g(c);
        g.arg(0, 0), g.call(0x19A800);  // the sound of a change
    }
    return 0;
}

// The glow behind the row: where each row is and how wide each label are two lists on the stack
std::uint32_t glow(Cpu &c) {
    if (!here()) return 0;
    const std::uint32_t sp = c.r[29].w[0];
    for (std::uint32_t i = 0; i < kRowsNow; ++i) st32(sp + 0x70 + i * 4, kGlowY[i]);
    st32(sp + 0x90 + kOurs * 4, ld32(kEnds + sounds_at_once * 4) + 7);
    return 0;
}

// The labels and values are in the drawing list: ours too
std::uint32_t draw(Cpu &) {
    if (!here()) return 0;
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade);
    const std::uint64_t letters = send_letters();
    Packet a(kPackets + buffer * kPacketRoom);
    sprite(a, letters, {0, sounds_at_once * kLabelRow, 256, kLabelRow}, {74, kOurY, 256, kLabelRow}, grey(sounds_at_once, alpha));
    underline(a, w + kLabels + buffer * kLabelsSize + kFirstLine, kFirstY, kOurY, alpha);
    bar(a, kOurY, settings().sounds, kMostSounds, grey(sounds_at_once, alpha));
    text(a, std::to_string(settings().sounds) + "x", 560, kOurY + 6, 60, grey(sounds_at_once, alpha));
    const std::uint32_t quads = a.close();
    link(a.start, quads);
    return 0;
}

// jal 0x102DC0(list, packet a1, quadwords a2): the two packets of the sound test
std::uint32_t test_drawn(Cpu &c) {
    if (!here()) return 0;
    const std::uint32_t quads = c.r[6].w[0], to = kLowered + (ld32(kBuffer) & 1) * kLoweredRoom + (quads == kTestQuads ? 0 : kTestQuads * 16);
    lowered(c.r[5].w[0], quads, to, kLabelRow);
    set(c, 5, to);
    return 0;
}

std::uint32_t leaves(Cpu &) {
    if (here()) graphics::save();
    return 0;
}
}  // namespace sound_page

void menu::every_frame() { renew_lettering(); }

void open_settings(const std::string &path) {
    g_file = path;
    std::FILE *f = path.empty() ? nullptr : os::open(path, "rb");
    if (!f) return;
    Settings &s = chosen();
    char line[256], name[64];
    int value;
    s.sounds = 0, s.power = 0;
    while (std::fgets(line, sizeof line, f)) {
        if (std::sscanf(line, " %63[a-z_] = %d", name, &value) != 2) continue;
        const std::string n = name;
        if (n == "view_distance") s.level_view = std::clamp(value, 1, 5);
        else if (n == "troop_distance") s.troop_view = std::clamp(value, 1, 5);
        else if (n == "soldiers") s.troops = std::clamp(value, 24, 384);
        else if (n == "squad_size") s.squad = value <= 0 ? 0 : std::clamp(value, 10, 20);
        else if (n == "field_of_view") s.fov = graphics::kFov + (std::clamp(value, graphics::kFov, graphics::kFovMost) - graphics::kFov) / graphics::kFovStep * graphics::kFovStep;
        else if (n == "original_game") s.original = value != 0;
        else if (n == "camera_height") s.height = std::clamp(value, 0, graphics::kHeights);
        else if (n == "cpu_power") s.power = std::clamp(value, 1, 4);
        else if (n == "mass_battles") s.crowded = value != 0;
        else if (n == "sounds_at_once") s.sounds = std::clamp(value, 1, kMostSounds);
    }
    std::fclose(f);
    if (!s.sounds) s.sounds = larger(s) ? kMostSounds : 1;  // a file from before there was this setting
    if (!s.power) s.power = heavier(s) ? kMorePower : 1;
    hold_widescreen(s.original);
    settings_from_environment();
}

}  // namespace dw4ce
