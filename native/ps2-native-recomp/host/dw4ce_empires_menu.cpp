// The GRAPHICS page of Empires' OPTIONS, and new rows on two of its other pages: ORIGINAL GAME, SQUAD SIZE and MASS BATTLES in GAME SETTINGS, SOUNDS
// AT ONCE in SOUND.
//
// That menu (the overlay OVL_OPT.BIN at 0x6A5000) has a seventh entry which never shows: INSTALL, for the console's hard disk. Its row, its
// icon, the large word behind the list, the way it slides to the top and state 6 of the menu are all there; only what the state did is gone.
// GRAPHICS takes its place. The pictures come from native/mods/build_menu_emp.py (menu_emp.bin in the game's folder); without that file the
// menu stays as it is.
//
// SAMURAI WARRIORS is an eighth row below it, when something from that disc is there. The game's list has room for seven, so its seventh row is one or the other (`seventh`): that on which the cursor
// stands, and the game moves it, opens it and lets it slide as its own. The other one of the two is drawn here beside it.
//
// The game draws the menu out of five tables: frames, boxes, the glow of the chosen row, pictures and lines of text. The page is written into
// entries that are free while it is open, so everything on it is drawn by the game's own code. What the rows mean is in dw4ce_menu.cpp.
//
// The other two pages stay the game's own. Where their things stand is in small tables the menu copies its entries from; the rows there move a
// little closer together, or down, and ours come in between, in entries the page does not use. While one of ours is chosen the game's page does not
// get to see the buttons that are for it.

#include "dw4ce_empires.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_screens.hpp"
#include "full_screen.hpp"

#include "../runtime/src/gs/gif.hpp"
#include "ps2/disc.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace dw4ce::empires {

using namespace ps2;

namespace {

// ---------------------------------------------------------------- the menu
constexpr std::uint32_t kArchive = 0x6AE050, kTextures = 0x6ADF20;  // its pictures in memory; the TEX0 of each in video memory
constexpr std::uint32_t kState = 0x6AE09C, kStateBefore = 0x6AE0A0, kCount = 0x6AE0A4, kCountTo = 0x6AE0A8, kSevenRows = 0x6AE0AC;
constexpr std::uint32_t kOurState = 6, kListState = 7;
constexpr std::uint32_t kHeld = 0x3C86DC, kPressed = 0x3C86E0, kRepeated = 0x3C86E4;
constexpr std::uint32_t kUp = 0x10, kDown = 0x40, kLeftRight = 0xA0, kRight = 0x20, kCross = 0x4000, kTriangle = 0x1000, kL1R1 = 0xC00, kR1 = 0x800;
constexpr std::uint32_t kGlowOn = 0x6A6B80, kGlowOff = 0x6A6B60;
constexpr std::uint32_t kSlideBack = 0x6A7EB0, kSetState = 0x6A8290, kSettingsOpen = 0x6AB450, kSettingsClose = 0x6AB340, kPlaySound = 0x195850, kSetHint = 0x1AE710, kSendPicture = 0x1339F0, kTextWidth = 0x138520;
constexpr std::uint32_t kHintChange = 0x12, kHintEnter = 0x22;  // "Select Change Back", "Select Enter Back"
enum Sound { kChanged, kMoved, kNoSound, kChosen, kBack };

constexpr std::uint32_t kFrames = 0x6AD450, kBoxes = 0x6AD2E0, kGlows = 0x6AD220, kSprites = 0x6AD4A0, kLines = 0x6AD190;
constexpr std::uint32_t kFrameSize = 14, kGlowSize = 12, kSpriteSize = 20, kLineSize = 0x46;
constexpr std::uint32_t kFramePlaces = 0x6AB680, kBoxPlaces = 0x6AB6B0, kGlowPlaces = 0x6AB780, kSpriteKinds = 0x6AB800, kKindSize = 18;  // how the entries are at first
constexpr std::uint32_t kShortLine = 0x6AD146, kOtherLine = 0x6AD100;  // two lines of text of another table, which only the page of the button setup uses
constexpr std::uint32_t kFirstSprite = 50, kSpriteRoom = 50;  // those of the button setup

// its pictures
constexpr std::uint32_t kPictures = 26, kLabels = 10, kWords = 14, kIcons = 15, kRowNames = 8, kChoices = 22, kChoicesLit = 23, kBar = 17, kBarLit = 18;

// ---------------------------------------------------------------- ours: the file, then what has to stay with a saved state
constexpr std::uint32_t kFile = 0x3E00000, kFileRoom = 0x20000, kMagic = 0x45344544, kVersion = 32;
constexpr std::uint32_t kReady = kFile + kFileRoom, kPhase = kReady + 4, kStep = kReady + 8, kRow = kReady + 12, kTex0 = kReady + 16;
constexpr std::uint32_t kGuests = kReady + 0x40, kGuestsPhase = kGuests + 4, kGuestsStep = kGuests + 8, kGuestsRow = kGuests + 12, kGuestsSay = kGuests + 16, kGuestsSet = kGuests + 20, kMiscWait = kGuests + 24;  // our rows on another page: which page; MISCELLANEOUS is opened from there: pictures until that page is gone, 0 it is not
constexpr std::uint32_t kEighth = kGuests + 28, kOtherStep = kGuests + 32;  // the seventh row of the list is SAMURAI WARRIORS; since how many pictures the list goes away
constexpr std::uint32_t kPageTexture = 0x3100;  // in video memory, between the background (its last page ends at 0x30CC) and the font (0x34C0): on the sheet of the weapons (weapon_sheet)
constexpr std::uint32_t kOwnTexture = 0x80;     // numbers of pictures from here on are ours: the page's, its words in grey and in yellow; then the second picture in the colours of the names in the list, the large words behind it and the names of the page
constexpr std::uint32_t kOwnTextures = 6, kMoreTexture = 0x3400, kMoreWide = 384, kMoreHigh = 256;  // the second picture, in video memory behind the page's: 384 wide, as high as it has lines
enum More { in_list = 3, behind_list, in_page };
static_assert(kTex0 + kOwnTextures * 8 <= kGuests);
enum Phase : std::uint32_t { closed, open, closing };
constexpr std::uint32_t kOpened = 29, kClosed = 12;  // frames

bool here_now() { return ld32(0x6A5450) == 0x27BDFF40u && ld32(0x6A79E0) == 0x8F838970u && ld32(0x6A7C10) == 0x27BDFF30u; }
bool ready() { return here_now() && ld32(kReady) == kMagic && ld32(kFile + 4) == kVersion; }

bool load_more();
bool load_file() {
    std::FILE *f = os::open(g_options.game_dir + "/menu_emp.bin", "rb");
    if (!f) return false;
    std::vector<std::uint8_t> data(kFileRoom);
    const std::size_t n = std::fread(data.data(), 1, data.size(), f);
    std::fclose(f);
    std::uint32_t head[2] = {};
    std::memcpy(head, data.data(), sizeof head);
    if (n < 0x40 || head[0] != kMagic || head[1] != kVersion) return false;
    for (std::uint32_t i = 0; i < ((n + 3) & ~std::size_t{3}); i += 4) {
        std::uint32_t v;
        std::memcpy(&v, data.data() + i, 4);
        st32(kFile + i, v);
    }
    return load_more();
}
std::vector<std::uint8_t> g_more;  // the second picture, half a byte a dot. It is sent from here (send_more), the console's memory has no room for it
bool load_more() {
    std::FILE *f = os::open(g_options.game_dir + "/menu_emp.bin", "rb");
    if (!f) return false;
    const std::uint32_t at = ld32(kFile + 8 + 8 * 8), size = std::min(ld32(kFile + 12 + 8 * 8), kMoreWide * kMoreHigh / 2);
    g_more.assign(size & ~15u, 0);
    std::fseek(f, static_cast<long>(at), SEEK_SET);
    const bool all = !g_more.empty() && std::fread(g_more.data(), 1, g_more.size(), f) == g_more.size();
    std::fclose(f);
    return all;
}
std::uint32_t part(int i) { return kFile + ld32(kFile + 8 + 8 * i); }
std::uint32_t part_size(int i) { return ld32(kFile + 12 + 8 * i); }

// The seventh row of one of the menu's pictures becomes ours
bool replace_row(std::uint32_t picture, int with) {
    const std::uint32_t archive = ld32(kArchive);
    std::uint32_t at = archive + ((4 + 4 * kPictures + 15) & ~15u);
    for (std::uint32_t i = 0; i < picture; ++i) at += ld32(archive + 4 + 4 * i) * 16;
    if (ld32(at) != 0x324D4954u) return false;  // "TIM2"
    const std::uint32_t size = ld32(at + 24), row = size / 7;
    if (row != part_size(with)) return false;
    const std::uint32_t to = at + 16 + ld16(at + 28) + 6 * row, from = part(with);
    for (std::uint32_t i = 0; i < row; i += 4) st32(to + i, ld32(from + i));
    return true;
}

// ---------------------------------------------------------------- the page
struct Box {
    int x, y, w, h;
};
constexpr int kNames = 50, kNameW = 160, kValues = 222, kValueW = 368, kBoxH = 20, kTop = 107, kLast = 335;
constexpr Box kFrame{53, 115, 534, 266}, kSaid{kValues, 335, kValueW, 50}, kSaidBelow{232, 341, 358, 50};
constexpr int kOwnH = 22;  // of a row in the page's picture: the card reads no further down than 1,024 (ROW_KEPT in build_menu_emp.py)
// The names in the page's picture, line by line (PAGE in build_menu_emp.py): from which column on, and how wide where two share a line (HALVES there). The picture is 192 wide, as the card
// keeps it anyway; what stands alone in its line is 160
constexpr struct Name { int row, line, at, w; } kNamesThere[] = {
    {graphics::level_view, 21, 0, 123}, {graphics::troop_view, 4, 0, 138}, {graphics::soldiers, 27, 114, 78}, {graphics::ally_bars, 33, 103, 89}, {graphics::field_of_view, 27, 0, 114},
    {graphics::camera_height, 15, 0, 160}, {graphics::turn_camera, 25, 0, 115}, {graphics::scene_bars, 37, 0, 97}, {graphics::center_camera, 12, 0, 160},
    {graphics::attack_centering, 9, 0, 134}, {graphics::cpu_power, 37, 97, 95}, {graphics::health_bars, 30, 0, 109}, {graphics::fps_unlock, 35, 0, 98}, {graphics::full_view, 32, 0, 103},
    {graphics::effects, 10, 0, 80}, {graphics::to_effects, 10, 0, 80}, {graphics::fx_shadows, 11, 0, 80}, {graphics::fx_shade, 0, 0, 160}, {graphics::fx_light, 25, 115, 77},
    {graphics::battle_fixes, 31, 0, 109}, {graphics::fx_surfaces, 31, 109, 83}, {graphics::enemy_morale, 21, 123, 69}, {graphics::fx_glow, 4, 138, 54}, {graphics::fx_reach, 3, 0, 160},
    {graphics::fx_sunbeams, 38, 0, 160}, {graphics::to_detail, 9, 134, 58}, {graphics::fx_lens, 20, 0, 126}, {graphics::fx_colors, 20, 126, 66}, {graphics::clash_shockwave, 1, 0, 160},
    {graphics::fx_edges, 23, 0, 121}, {graphics::resolution, 33, 0, 103}, {graphics::to_system, 23, 121, 71}, {graphics::upscaling, 34, 101, 91}, {graphics::to_camera, 22, 123, 69},
    {graphics::texture_filter, 17, 0, 160}, {graphics::detail_distance, 18, 0, 160}, {graphics::scenery_detail, 14, 0, 160}, {graphics::aspect, 28, 0, 160},
    {graphics::sound_distance, 5, 0, 160}, {graphics::frame_skip, 35, 98, 94}, {graphics::clash_camera, 22, 0, 123}, {graphics::renderer, 30, 109, 83}, {graphics::turn_speed, 36, 0, 98},
    {graphics::buttons, 26, 115, 77}, {graphics::vsync, 8, 136, 56}, {graphics::squad_size, 36, 98, 94}, {graphics::clash_bar, 32, 103, 89}, {graphics::mass_battles, 24, 0, 160},
    {graphics::bodyguard_force, 2, 0, 160}, {graphics::unique_officers, 6, 0, 160}, {graphics::horse_whistle, 19, 0, 160}, {graphics::names_and_life, 16, 0, 160},
    {graphics::musou_pause, 26, 0, 115}, {graphics::gate_walls, 34, 0, 101}, {graphics::charge_reward, 8, 0, 136}, {graphics::smarter_cpu, 29, 0, 160}, {graphics::to_misc, 13, 0, 160},
    {graphics::sounds_at_once, 7, 0, 160}};
constexpr int kWordRow = 39;     // the line of that picture with LARGE and HUGE; six more pairs of words below
constexpr int row_y(int row) {  // the last one stands apart
    const int page = graphics::page_of(row), at = row - graphics::first_of(page);
    return graphics::resets(row) ? kLast : kTop - 3 + at * (page >= 3 ? 21 : 29);  // those have many rows
}
constexpr int name_row(int row) {  // the line its name is in
    for (const Name &n : kNamesThere)
        if (n.row == row) return n.line;
    return 0;
}

void put(std::uint32_t at, Box b) { st16(at, static_cast<std::uint16_t>(b.x)), st16(at + 2, static_cast<std::uint16_t>(b.y)), st16(at + 4, static_cast<std::uint16_t>(b.w)), st16(at + 6, static_cast<std::uint16_t>(b.h)); }

// What of the names stands in the second picture (MORE in build_menu_emp.py): from which column and line on; as wide as the others
constexpr struct { int row, at, line; } kNamesInMore[] = {{graphics::skip_silent_scenes, 0, 72}, {graphics::steady_fog, 160, 72}, {graphics::animation_detail, 0, 94}, {graphics::bars_by_distance, 160, 94}};

// A frame or a box, `grown` from 0 to 1 out of its middle
void box(std::uint32_t entry, Box b, float grown) {
    const int w = static_cast<int>(static_cast<float>(b.w) * grown), h = static_cast<int>(static_cast<float>(b.h) * grown);
    st8(entry, static_cast<std::uint8_t>(100 * grown)), st8(entry + 1, 0), st8(entry + 2, 0);
    put(entry + 6, {b.x + b.w / 2 - w / 2, b.y + b.h / 2 - h / 2, w, h});
}

struct Sprites {
    std::uint32_t next = 0, alpha;
    int middle = 14;    // of a row's box: 28 on the game's own pages
    bool grey = false;  // what is added now has no say while ORIGINAL GAME is on
    int under = 0, under_to = 0;  // between these the list of resolutions lies over the choices
    void add(std::uint32_t picture, Box to, int u, int v, int h = 0) {  // h: how high the piece is in its picture, when it is drawn lower
        if (next == kSpriteRoom || (to.x >= kValues && to.y + to.h / 2 > under && to.y + to.h / 2 < under_to)) return;
        const std::uint32_t at = kSprites + (kFirstSprite + next++) * kSpriteSize;
        st8(at, 0x80), st8(at + 1, 0x80), st8(at + 2, static_cast<std::uint8_t>(picture)), st8(at + 3, static_cast<std::uint8_t>(grey ? alpha * 3 / 10 : alpha));
        put(at + 4, to);
        put(at + 12, {u, v, to.w, h ? h : to.h});
    }
};

int text_width(const Cpu &c, const std::string &s) {
    Guest g(c);
    for (std::uint32_t i = 0; i <= s.size(); ++i) st8(g.scratch + 16 + i, i < s.size() ? static_cast<std::uint8_t>(s[i]) : 0);
    g.arg(0, g.scratch + 16), g.arg(1, 640), g.arg(2, 0x12), g.arg(3, g.scratch), g.call(kTextWidth);
    return static_cast<int>(ld32(g.scratch));
}

// Two lines, broken where the text says or where the box ends
void say(const Cpu &c, const Box &in, const std::string &s, std::uint32_t alpha) {
    std::string lines[2];
    int line = 0;
    std::size_t at = 0;
    while (at < s.size() && line < 2) {
        const std::size_t end = std::min(s.find_first_of(" \n", at), s.size());
        const std::string word = s.substr(at, end - at), longer = lines[line].empty() ? word : lines[line] + ' ' + word;
        if (line == 0 && !lines[0].empty() && (longer.size() > 0x3F || text_width(c, longer) > in.w - 24)) lines[++line] = word;
        else lines[line] = longer.substr(0, 0x3F);
        if (end < s.size() && s[end] == '\n') ++line;
        at = end + 1;
    }
    const bool one = lines[1].empty();
    for (std::uint32_t i = 0; i < 2; ++i) {
        const std::uint32_t to = kLines + i * kLineSize;
        for (std::uint32_t k = 0; k < 0x40; ++k) st8(to + 6 + k, k < lines[i].size() ? static_cast<std::uint8_t>(lines[i][k]) : 0);
        st16(to + 2, static_cast<std::uint16_t>(in.x + 12)), st16(to + 4, static_cast<std::uint16_t>(in.y + (one ? 15 : 5 + 20 * static_cast<int>(i))));
        st8(to + 1, static_cast<std::uint8_t>(alpha));
        st8(to, !lines[i].empty() && alpha != 0);
    }
}

float share(std::uint32_t step, std::uint32_t from, std::uint32_t frames) { return std::clamp((static_cast<float>(step) - static_cast<float>(from)) / static_cast<float>(frames), 0.0f, 1.0f); }

// The bar of a volume, 15 blocks of 20, and one of the words to choose from: the game's or, with `ours`, one of the page's picture
void bar(Sprites &p, int y, int at, int steps, int h = 32) {
    p.add(kBar, {254, y + p.middle - h / 2, 300, h}, 0, 0, 32);
    if (at) p.add(kBarLit, {254, y + p.middle - h / 2, (15 * at + steps / 2) / steps * 20, h}, 0, 0, 32);
}
void word(Sprites &p, int x, int y, bool ours, int u, int v, bool lit) {
    const int h = ours ? kOwnH : 24;
    p.add(ours ? kOwnTexture + (lit ? 2 : 1) : lit ? kChoicesLit : kChoices, {x, y + p.middle - h / 2, 80, h}, u, v);
}
void on_or_off(Sprites &p, int x, int y, bool on) { word(p, x, y, false, 0, 48, on), word(p, x + 84, y, false, 0, 72, !on); }
void name(Sprites &p, int x, int y, int row) {
    for (const Name &n : kNamesThere)
        if (n.row == row) return p.add(kOwnTexture, {x + (kNameW - n.w) / 2, y + p.middle - kOwnH / 2, n.w, kOwnH}, n.at, kOwnH * n.line);
    for (const auto &n : kNamesInMore)
        if (n.row == row) return p.add(kOwnTexture + in_page, {x, y + p.middle - kOwnH / 2, kNameW, kOwnH}, n.at, n.line);
}

void page_number(int page, int of, std::uint32_t alpha) {
    const std::string which = std::string(settings().xbox ? "LB RB  " : "L1 R1  ") + std::to_string(page + 1) + "/" + std::to_string(of);
    st8(kShortLine, alpha != 0), st8(kShortLine + 1, static_cast<std::uint8_t>(alpha)), st16(kShortLine + 2, 484), st16(kShortLine + 4, 70);
    for (std::uint32_t i = 0; i <= which.size(); ++i) st8(kShortLine + 6 + i, static_cast<std::uint8_t>(which[i]));
}

void page_name(int page, std::uint32_t alpha) {
    std::string which = std::string(settings().xbox ? "LB RB  " : "L1 R1  ") + graphics::kPageNames[page];
    if (!page || page >= graphics::kMisc) alpha = 0;
    st8(kShortLine, alpha != 0), st8(kShortLine + 1, static_cast<std::uint8_t>(alpha)), st16(kShortLine + 2, 424), st16(kShortLine + 4, 70);
    for (std::uint32_t i = 0; i <= which.size(); ++i) st8(kShortLine + 6 + i, i < which.size() ? static_cast<std::uint8_t>(which[i]) : 0);
}

constexpr Box kList{kValues, 188, kValueW, 144};  // the resolutions, below FULL SCREEN
constexpr std::uint32_t kListEntry = 25;       // the last of the menu's 26 boxes
static_assert(2 * graphics::kMostRows <= kListEntry);
void put_line(std::uint32_t to, const std::string &s, int x, int y, std::uint32_t alpha) {
    st8(to, alpha != 0), st8(to + 1, static_cast<std::uint8_t>(alpha)), st16(to + 2, static_cast<std::uint16_t>(x)), st16(to + 4, static_cast<std::uint16_t>(y));
    for (std::uint32_t k = 0; k < 0x40; ++k) st8(to + 6 + k, k < s.size() && k < 0x3F ? static_cast<std::uint8_t>(s[k]) : 0);
}

void show(const Cpu &c) {
    using namespace graphics;
    const Settings &s = settings();
    const std::uint32_t step = ld32(kStep), row = ld32(kRow);
    const int page = page_of(static_cast<int>(row)), first = first_of(page), last = first + rows_of(page) - 1;  // of the page that shows
    const bool opens = ld32(kPhase) == open;
    const float frame = opens ? share(step, 16, 8) : 1 - share(step, 4, 8), boxes = opens ? share(step, 20, 8) : 1 - share(step, 0, 8);
    const std::uint32_t alpha = static_cast<std::uint32_t>(128 * (opens ? share(step, 24, 4) : 1 - share(step, 0, 4)));

    box(kFrames, kFrame, frame);
    const bool list = screens::is_open() && page == 4 && alpha, names = page == 0;  // names: of the pages, with nothing beside them
    for (int i = 0; i < kMostRows; ++i) {  // on the shorter page nothing is seen of the last ones
        const int r = std::min(first + i, last);
        const float size = first + i <= last && !absent(first + i) ? boxes : 0;
        box(kBoxes + static_cast<std::uint32_t>(2 * i) * kFrameSize, {kNames, row_y(r), kNameW, kBoxH}, size);
        box(kBoxes + static_cast<std::uint32_t>(2 * i + 1) * kFrameSize, names && i == kMostRows - 1 || !names && r == last ? kSaid : Box{kValues, row_y(r), kValueW, kBoxH}, names ? i == kMostRows - 1 ? boxes : 0 : list && r > full_view && r != last ? 0 : size);
    }
    box(kBoxes + kListEntry * kFrameSize, kList, list ? 1.0f : 0.0f);
    const bool glows = opens && step == kOpened;
    st8(kGlows, glows);
    if (glows) put(kGlows + 4, {kNames, row_y(static_cast<int>(row)), kNameW, kBoxH});

    Sprites p{0, alpha, kBoxH / 2};
    if (list) p.under = kList.y, p.under_to = kList.y + kList.h;
    if (alpha) {
        for (int i = first; i < last + names; ++i)
            if (!absent(i)) p.grey = off(i), name(p, kNames, row_y(i), i);
        p.grey = off(last);
        if (!names) p.add(kRowNames, {kNames, kLast + p.middle - 12, kNameW, 24}, 0, 24);
        const auto bar_of = [&](int r, int at, int steps) { p.grey = off(r), bar(p, row_y(r), at, steps, 26); };  // the rows stand close
        const auto pair = [&](int r, int words, bool second) { p.grey = off(r), word(p, 244, row_y(r), true, 0, kOwnH * (kWordRow + words), !second), word(p, 328, row_y(r), true, 80, kOwnH * (kWordRow + words), second); };
        if (page == 4) {
            bar_of(resolution, scale(), 4), bar_of(cpu_power, s.power, 4), bar_of(fps_unlock, s.fps + 1, kFpsSteps + 1);
            pair(aspect, 1, wide()), pair(renderer, 2, s.vulkan), pair(buttons, 4, s.xbox);
            p.grey = off(upscaling), word(p, 244, row_y(upscaling), false, 0, 72, !s.upscaling), word(p, 328, row_y(upscaling), true, 80, kOwnH * (kWordRow + 3), s.upscaling != 0);
            p.grey = false, on_or_off(p, 244, row_y(vsync), s.vsync), on_or_off(p, 244, row_y(frame_skip), s.frame_skip);
            const int screen = full_screen::mode(s.full);
            word(p, 244, row_y(full_view), false, 0, 72, !screen), word(p, 328, row_y(full_view), false, 0, 48, screen == full_screen::kFull);
            word(p, 412, row_y(full_view), true, 80, kOwnH * name_row(effects), screen == full_screen::kExclusive);  // it stands beside EFFECTS
        } else if (page == 3) {
            for (int r = effects; r < fx_defaults; ++r) {
                if (!fx_switch(r)) bar_of(r, fx_level(r), kLevels);
                else p.grey = off(r), on_or_off(p, 244, row_y(r), fx_level(r) != 0);
            }
        } else if (page == 2) {
            bar_of(level_view, s.level_view, 5), bar_of(troop_view, s.troop_view, 5), bar_of(soldiers, troop_step() + 1, troop_steps());
            bar_of(texture_filter, s.filter + 1, kFilters + 1), bar_of(detail_distance, s.detail, 5), bar_of(animation_detail, animation_step() + 1, 5), bar_of(scenery_detail, s.objects + 1, 6);
            p.grey = off(steady_fog), on_or_off(p, 244, row_y(steady_fog), s.steady_fog);
        }
    }
    if (alpha && page == 1) {
        const auto bar_of = [&](int r, int at, int steps) { p.grey = off(r), bar(p, row_y(r), at, steps, 26); };
        bar_of(field_of_view, fov_step() + 1, fov_steps()), bar_of(camera_height, s.height + 1, kHeights + 1), bar_of(turn_speed, turn_step() + 1, kTurnSteps);
        p.grey = off(turn_camera);
        word(p, 244, row_y(turn_camera), false, 0, 48, s.turn == 1), word(p, 328, row_y(turn_camera), true, 0, kOwnH * (kWordRow + 3), s.turn == 2), word(p, 412, row_y(turn_camera), false, 0, 72, !s.turn);
        on_or_off(p, 244, row_y(center_camera), s.center), on_or_off(p, 244, row_y(attack_centering), s.center_attack), on_or_off(p, 244, row_y(scene_bars), s.scene_bars);
    }
    if (alpha && page >= kMisc)
        for (int r = first; r < last; ++r) {
            if (absent(r)) continue;
            p.grey = off(r);
            if (r != horse_whistle) on_or_off(p, 244, row_y(r), switched_on(r));
            else word(p, 244, row_y(r), true, 0, kOwnH * (kWordRow + 5), s.whistle == 1), word(p, 328, row_y(r), true, 80, kOwnH * (kWordRow + 5), s.whistle == 2), word(p, 412, row_y(r), false, 0, 72, !s.whistle);
        }
    for (std::uint32_t i = p.next; i < kSpriteRoom; ++i) st8(kSprites + (kFirstSprite + i) * kSpriteSize + 3, 0);
    if (list) {  // three rows above the chosen one and three below it, each three one text; there are no more texts, so nothing is said meanwhile
        std::string above, below;  // (a break is not followed by an empty row: the game's routine leaves out what comes after it)
        int gone = 0;
        for (int i = 1; i <= screens::kAround; ++i) {
            if (const std::string t = screens::line(i - 1 - screens::kAround); t.empty()) ++gone;
            else above += (above.empty() ? "" : "\n") + t;
            if (const std::string t = screens::line(i); !t.empty()) below += (below.empty() ? "" : "\n") + t;
        }
        put_line(kLines, above, kList.x + 14, kList.y + 2 + 20 * gone, above.empty() ? 0 : alpha / 2), put_line(kLines + kLineSize, below, kList.x + 14, kList.y + 2 + 20 * (screens::kAround + 1), below.empty() ? 0 : alpha / 2);
        put_line(kOtherLine, screens::line(0), kList.x + 14, kList.y + 2 + 20 * screens::kAround, alpha);
    } else {
        say(c, kSaid, alpha ? description(static_cast<int>(row)) : std::string(), alpha), st8(kOtherLine, 0);
    }
    measure_descriptions([&c](const std::string &s) { return text_width(c, s); }, std::min(kSaid.w, kSaidBelow.w) - 24);
    page_name(page, alpha);
}

// The entries as the menu's other pages expect them
void give_back(std::uint32_t first_box, std::uint32_t boxes, std::uint32_t glow) {
    for (std::uint32_t i = first_box; i < first_box + boxes; ++i) st8(kBoxes + i * kFrameSize, 0);
    st8(kGlows + glow * kGlowSize, 0);
    for (std::uint32_t i = 0; i < 8; i += 2) st16(kGlows + glow * kGlowSize + 4 + i, ld16(kGlowPlaces + glow * 8 + i));
    for (std::uint32_t k = kFirstSprite; k < kFirstSprite + kSpriteRoom; ++k) {
        const std::uint32_t at = kSprites + k * kSpriteSize, like = kSpriteKinds + k * kKindSize;
        st8(at, 0x80), st8(at + 1, 0x80), st8(at + 2, ld8(like)), st8(at + 3, 0);
        for (std::uint32_t i = 0; i < 16; i += 2) st16(at + 4 + i, ld16(like + 2 + i));
    }
}
void give_back_line(std::uint32_t at) { st8(at, 0), st8(at + 1, 0x80), st8(at + 6, 0); }
void give_back_lines() { give_back_line(kLines), give_back_line(kLines + kLineSize); }

void play(const Cpu &c, Sound n) {
    Guest g(c);
    g.arg(0, n), g.call(kPlaySound);
}
void hint(const Cpu &c, int row) {
    Guest g(c);
    g.arg(0, graphics::resets(row) || graphics::leads(row) ? kHintEnter : kHintChange), g.arg(1, 0), g.arg(2, 1), g.call(kSetHint);
}
void glow_from(std::uint32_t at, std::uint32_t change, std::uint32_t glow = 0) { st8(kGlows + glow * kGlowSize + 2, static_cast<std::uint8_t>(at)), st8(kGlows + glow * kGlowSize + 3, static_cast<std::uint8_t>(change)); }

void buttons(const Cpu &c) {
    using namespace graphics;
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated);
    int row = static_cast<int>(ld32(kRow) % kAllRows);
    if (row != full_view) screens::g_at = -1;  // the page was left with Select + Start while the list was open
    if (screens::is_open()) {
        const int did = screens::buttons(pressed, repeated);
        if (did != screens::nothing) play(c, did == screens::taken ? kChosen : did == screens::left ? kBack : kMoved);
        if (!screens::is_open()) hint(c, row);
        return;
    }
    if ((pressed & 0x1000) && page_of(row) == kMisc) {  // back to GAME SETTINGS, once this page is gone (option_frame)
        save(), play(c, kBack);
        st32(kPhase, closing), st32(kStep, 0);
    } else if ((pressed & 0x1000) && page_of(row) && page_of(row) != kSamurai) {  // back to the names
        save();
        row = page_of(row) - 1;
        st32(kRow, static_cast<std::uint32_t>(row));
        glow_from(23, 1), hint(c, row), play(c, kBack);
    } else if (pressed & 0x1000) {
        save();
        st32(kStateBefore, kOurState), st32(kState, kListState);
        Guest(c).call(kSlideBack);
        play(c, kBack);
        st32(kPhase, closing), st32(kStep, 0);
    } else if (repeated & 0x50) {
        row = next_row(row, repeated & 0x40 ? 1 : -1);
        st32(kRow, static_cast<std::uint32_t>(row));
        glow_from(23, 1), hint(c, row), play(c, kMoved);
    } else if ((pressed & 0xC00) && page_of(row)) {  // L1, R1: the other page
        row = other_page(row, pressed & 0x800 ? 1 : -1);
        st32(kRow, static_cast<std::uint32_t>(row));
        glow_from(23, 1), hint(c, row), play(c, kMoved);
    } else if (pressed & 0x4000) {
        if (leads(row)) {
            row = first_of(row + 1);
            st32(kRow, static_cast<std::uint32_t>(row));
            glow_from(23, 1), hint(c, row), play(c, kChosen);
        }
        if (resets(row) && set_defaults(row)) play(c, kChosen);
        if (row == full_view && screens::open()) hint(c, kAllRows - 1), play(c, kChosen);  // "Select Enter Back", as on the last row
    } else if (repeated & 0xA0) {
        if (change(row, repeated & 0x20 ? 1 : -1)) play(c, kChanged);
    }
}

// ---------------------------------------------------------------- our rows on the game's own pages
struct Guests {
    std::uint32_t state, row_at;    // of the page, and where its chosen row is
    int above, last;                // the game's row ours stand below, and its last one, which sets everything back
    int rows[5][3], y[3], count, sets;  // L1 and R1 go from one set of rows to the next
    Box name, value;                // y is the row's
    std::uint32_t first_box, glow;  // entries the page does not use
    std::uint32_t first_glow;       // that of the game's first row
    bool says;
};
constexpr Guests kGuestRows[] = {
    {0, 0x6AE064, 1, 2, {{graphics::squad_size, graphics::mass_battles, graphics::bodyguard_force}, {graphics::unique_officers, graphics::smarter_cpu, graphics::to_misc}, {graphics::names_and_life, graphics::health_bars, -1}, {graphics::ally_bars, graphics::bars_by_distance, graphics::enemy_morale}}, {214, 253, 292}, 3, 4, {60, 0, 160, 28}, {232, 0, 358, 28}, 5, 5, 0, true},
    {2, 0x6AE07C, 2, 4, {{graphics::sounds_at_once, graphics::sound_distance}}, {233, 267}, 2, 1, {50, 0, 160, 28}, {222, 0, 368, 28}, 0, 0, 9, false},
};
int row_of(const Guests &g, int i) { return g.rows[ld32(kGuestsSet) % static_cast<std::uint32_t>(g.sets)][i]; }
int count_of(const Guests &g) {  // -1: this set has a row less
    int n = 0;
    while (n < g.count && row_of(g, n) >= 0) ++n;
    return n;
}
constexpr int kTestTextY = 0xFD;  // the line of the sound test
constexpr int kTestLower = 52, kPageLower = 34;

// The game's rows make room. SOUND: the four below the first closer together; GAME SETTINGS: the last one down, and everything as wide as on the other pages
void make_room() {
    struct Row {
        std::uint32_t first, last;
        int y;
    };
    const auto put_y = [](std::uint32_t at, int y) { st16(at, static_cast<std::uint16_t>(y)); };
    for (const Row &r : {Row{0x0F, 0x0F, 165}, {0x14, 0x14, 165}, {0x10, 0x10, 199}, {0x15, 0x15, 199}, {0x11, 0x11, 249 + kTestLower}, {0x16, 0x16, 249 + kTestLower}, {0x12, 0x12, 303 + kPageLower}, {2, 2, 350}})
        put_y(kBoxPlaces + r.first * 8 + 2, r.y);
    for (const Row &r : {Row{10, 10, 165}, {11, 11, 199}, {12, 12, 249 + kTestLower}, {13, 13, 303 + kPageLower}, {2, 2, 350}}) put_y(kGlowPlaces + r.first * 8 + 2, r.y), put_y(kGlows + r.first * kGlowSize + 6, r.y);
    for (const Row &r : {Row{0x63, 0x63, 167}, {0x64, 0x64, 201}, {0x65, 0x65, 251 + kTestLower}, {0x66, 0x66, 305 + kPageLower}, {0x6B, 0x6C, 163}, {0x6D, 0x6E, 197}, {0x75, 0x7A, 255 + kTestLower}, {0x1E, 0x1E, 352}})
        for (std::uint32_t k = r.first; k <= r.last; ++k) put_y(kSpriteKinds + k * kKindSize + 4, r.y), put_y(kSprites + k * kSpriteSize + 6, r.y);
    put_y(kFramePlaces + 3 * 8 + 6, 206 + kPageLower);
    st16(kFramePlaces + 4, 524), st16(kFramePlaces + 6, 251);
    for (const std::uint32_t i : {3u, 4u}) st16(kBoxPlaces + i * 8 + 4, 358);
}

void show_guests(const Cpu &c, const Guests &g) {
    using namespace graphics;
    const Settings &s = settings();
    const std::uint32_t step = ld32(kGuestsStep), row = ld32(kGuestsRow), say_step = ld32(kGuestsSay);
    const bool opens = ld32(kGuestsPhase) == open;
    const float boxes = opens ? share(step, 20, 8) : 1 - share(step, 0, 8);
    const std::uint32_t alpha = static_cast<std::uint32_t>(128 * (opens ? share(step, 24, 4) : 1 - share(step, 0, 4)));
    const auto at = [](Box b, int y) { return b.y = y, b; };
    for (int i = 0; i < g.count; ++i) {
        const float there = row_of(g, i) < 0 ? 0 : boxes;
        box(kBoxes + (g.first_box + static_cast<std::uint32_t>(2 * i)) * kFrameSize, at(g.name, g.y[i]), there);
        box(kBoxes + (g.first_box + static_cast<std::uint32_t>(2 * i + 1)) * kFrameSize, at(g.value, g.y[i]), row_of(g, i) == to_misc ? 0 : there);
    }
    const std::uint32_t glow = kGlows + g.glow * kGlowSize;
    st8(glow, opens && row != 0);
    if (row) put(glow + 4, at(g.name, g.y[row - 1]));

    Sprites p{0, alpha};
    if (alpha)
        for (int i = 0; i < g.count; ++i) {
            const int r = row_of(g, i), y = g.y[i];
            if (r < 0) continue;
            p.grey = off(r);
            name(p, g.name.x, y, r);
            if (r == squad_size) word(p, 232, y, false, 0, 96, squad_step() == 0), word(p, 316, y, true, 0, kOwnH * kWordRow, squad_step() == 1), word(p, 400, y, true, 80, kOwnH * kWordRow, squad_step() == 2);
            else if (r == horse_whistle) word(p, 232, y, true, 0, kOwnH * (kWordRow + 5), s.whistle == 1), word(p, 316, y, true, 80, kOwnH * (kWordRow + 5), s.whistle == 2), word(p, 400, y, false, 0, 72, !s.whistle);
            else if (r == names_and_life) word(p, 232, y, false, 0, 48, s.names == 1), word(p, 316, y, true, 80, kOwnH * name_row(fx_shadows), s.names == 2), word(p, 400, y, false, 0, 72, !s.names);  // NAMED stands beside SHADOWS
            else if (r == enemy_morale) word(p, 232, y, false, 0, 96, !s.morale_row), word(p, 316, y, true, 80, kOwnH * (kWordRow + 6), s.morale_row);
            else if (r == health_bars) word(p, 232, y, false, 0, 96, !s.bars), word(p, 316, y, true, 0, kOwnH * (kWordRow + 6), s.bars == 1), word(p, 400, y, true, 80, kOwnH * (kWordRow + 6), s.bars == 2);
            else if (r == sounds_at_once) bar(p, y, s.sounds, kMostSounds);
            else if (r == sound_distance) bar(p, y, s.reach, kMostReach);
            else if (r != to_misc) on_or_off(p, 232, y, switched_on(r));
        }
    for (std::uint32_t i = p.next; i < 14; ++i) st8(kSprites + (kFirstSprite + i) * kSpriteSize + 3, 0);  // no more than ours: the last of the others are the SOUND page's

    if (g.says) {
        const float grown = std::min(share(say_step, 0, 6), boxes);
        box(kBoxes + (g.first_box + static_cast<std::uint32_t>(2 * g.count)) * kFrameSize, kSaidBelow, grown);
        const bool speaks = row && say_step >= 6;
        say(c, kSaidBelow, speaks ? description(row_of(g, static_cast<int>(row) - 1)) : std::string(), speaks ? alpha : 0);
        page_number(static_cast<int>(ld32(kGuestsSet)) % g.sets, g.sets, alpha);
    } else {
        for (int k = 0; k < g.count; ++k) {
            const std::string number = std::to_string(k ? s.reach : s.sounds) + "x";
            const std::uint32_t line = k ? kOtherLine : kShortLine;
            st8(line, alpha != 0), st8(line + 1, static_cast<std::uint8_t>(off(row_of(g, k)) ? alpha * 3 / 10 : alpha));
            st16(line + 2, 558), st16(line + 4, static_cast<std::uint16_t>(g.y[k] + 4));
            for (std::uint32_t i = 0; i < 4; ++i) st8(line + 6 + i, i < number.size() ? static_cast<std::uint8_t>(number[i]) : 0);
        }
    }
}

// The page is open. What is for our rows is done here and taken out of the buttons, before the game's page looks at them
void guest_buttons(const Cpu &c, const Guests &g) {
    using namespace graphics;
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated), now = ld32(kGuestsRow);
    const int games = static_cast<int>(ld32(g.row_at)), count = count_of(g);
    if (pressed & kTriangle) return;
    const auto taken = [](std::uint32_t buttons) {
        for (const std::uint32_t at : {kHeld, kPressed, kRepeated}) st32(at, ld32(at) & ~buttons);
    };
    const auto glows = [&](std::uint32_t what, int row) {
        Guest w(c);
        w.arg(0, g.first_glow + static_cast<std::uint32_t>(row)), w.call(what);
    };
    int to = static_cast<int>(now), row = games;
    if (repeated & kUp) {
        if (now) --to, row = g.above;
        else if (games == g.above + 1) to = count;
    } else if (repeated & kDown) {
        if (now) to = to == count ? 0 : to + 1, row = g.above + 1;
        else if (games == g.above) to = 1;
    }
    if (g.sets > 1 && (pressed & kL1R1)) {
        st32(kGuestsSet, (ld32(kGuestsSet) + (pressed & kR1 ? 1 : static_cast<std::uint32_t>(g.sets) - 1)) % static_cast<std::uint32_t>(g.sets));
        if (now > static_cast<std::uint32_t>(count_of(g))) st32(kGuestsRow, static_cast<std::uint32_t>(count_of(g)));
        if (const std::uint32_t is = ld32(kGuestsRow)) hint(c, row_of(g, static_cast<int>(is) - 1));
        play(c, kMoved), taken(kUp | kDown | kLeftRight | kCross | kL1R1);
    } else if (to != static_cast<int>(now)) {
        if (!now) glows(kGlowOff, games);
        if (to) glow_from(23, 1, g.glow), row = g.above;
        st32(g.row_at, static_cast<std::uint32_t>(row)), st32(kGuestsRow, static_cast<std::uint32_t>(to));
        if (!to) glows(kGlowOn, row);
        // the line at the foot of the picture: while the sound test plays there is one more button in it
        const std::uint32_t lines = g.state == 0 ? 0x6ACBB0 : ld32(0x6AE084) == 0x28 ? 0x6ACAE0 : 0x6ACB00;
        Guest w(c);
        w.arg(0, to && row_of(g, to - 1) == to_misc ? kHintEnter : ld32(lines + static_cast<std::uint32_t>(row) * 4)), w.arg(1, 0), w.arg(2, 1), w.call(kSetHint);
        play(c, kMoved);
        taken(kUp | kDown | kLeftRight | kCross);
    } else if (now && (pressed & kCross) && row_of(g, static_cast<int>(now) - 1) == to_misc) {
        // The game's page is closed as for its own way out, but the state is ours then, and nothing slides back into the list
        Guest w(c);
        w.arg(0, kOurState), w.call(kSetState);
        Guest(c).call(kSettingsClose);
        play(c, kChosen), st32(kMiscWait, kClosed + 10);
        taken(kUp | kDown | kLeftRight | kCross);
    } else if (now) {
        if ((repeated & kLeftRight) && change(row_of(g, static_cast<int>(now) - 1), repeated & kRight ? 1 : -1)) play(c, kChanged);
        taken(kUp | kDown | kLeftRight | kCross);
    } else if ((pressed & kCross) && games == g.last) {
        if (g.state == 0) set_battle_defaults();
        else set_sound_defaults();
    }
}

// Every frame of the menu while another page than GRAPHICS is open or about to be
void guests(const Cpu &c, std::uint32_t state) {
    const std::uint32_t page = ld32(kGuests);
    if (!page) {
        for (std::uint32_t i = 0; i < std::size(kGuestRows); ++i)
            if (state == kGuestRows[i].state) st32(kGuests, i + 1), st32(kGuestsPhase, open), st32(kGuestsStep, 0), st32(kGuestsRow, 0), st32(kGuestsSay, 0);
        return;
    }
    const Guests &g = kGuestRows[(page - 1) % std::size(kGuestRows)];
    if (ld32(kGuestsPhase) == open && state != g.state) graphics::save(), st32(kGuestsPhase, closing), st32(kGuestsStep, 0);
    const std::uint32_t step = std::min(ld32(kGuestsStep) + 1, 1000u);
    st32(kGuestsStep, step);
    if (ld32(kGuestsPhase) == closing && step >= kClosed) {
        st32(kGuests, 0);
        give_back(g.first_box, static_cast<std::uint32_t>(2 * g.count) + g.says, g.glow);
        if (g.says) give_back_lines();
        give_back_line(kShortLine), give_back_line(kOtherLine);
        return;
    }
    if (ld32(kGuestsPhase) == open && step > kOpened + 1) guest_buttons(c, g);
    const std::uint32_t said = ld32(kGuestsSay);
    st32(kGuestsSay, ld32(kGuestsRow) ? std::min(said + 1, 6u) : said ? said - 1 : 0);
    if (g.state == 2 && ld16(kLines + 4) == kTestTextY) st16(kLines + 4, kTestTextY + kTestLower);
    show_guests(c, g);
}

// The second picture goes to video memory as it is
void send_more() {
    static std::vector<std::uint8_t> packet;
    if (packet.empty()) {
        const auto add = [&](std::uint64_t low, std::uint64_t high) {
            const std::uint64_t q[2] = {low, high};
            packet.insert(packet.end(), reinterpret_cast<const std::uint8_t *>(q), reinterpret_cast<const std::uint8_t *>(q + 1) + 8);
        };
        constexpr std::uint64_t kLast = 1ull << 15, kRegisters = 1ull << 60, kImage = 2ull << 58;
        const std::uint64_t lines = g_more.size() * 2 / kMoreWide;
        add(4 | kRegisters, 0xE);
        add(std::uint64_t{kMoreTexture} << 32 | std::uint64_t{kMoreWide / 64} << 48 | 0x14ull << 56, 0x50);  // to where, four bits each
        add(0, 0x51), add(kMoreWide | lines << 32, 0x52), add(0, 0x53);
        add(g_more.size() / 16 | kImage, 0);
        packet.insert(packet.end(), g_more.begin(), g_more.end());
        add(1 | kLast | kRegisters, 0xE), add(0, 0x3F);  // what was read of the old one is forgotten
    }
    gif::transfer(3, packet.data(), static_cast<std::uint32_t>(packet.size() / 16));
}

// The page's own picture has the palette of the other pages' names, which is written over with the same colours
void send_picture(const Cpu &c) {
    constexpr std::uint64_t kPalette = std::uint64_t{0x3FFF} << 37;
    const auto palette_of = [](std::uint32_t picture) { return ld64(kTextures + picture * 8) & kPalette; };
    Guest g(c);
    g.arg(0, part(3)), g.arg(1, kPageTexture), g.arg(2, static_cast<std::uint32_t>(palette_of(kRowNames) >> 37)), g.arg(3, g.scratch), g.arg(4, g.scratch + 4);
    g.call(kSendPicture);
    const std::uint64_t tex0 = static_cast<std::uint64_t>(g.w.r[2].sd[0]);
    constexpr std::uint64_t kPlace = (std::uint64_t{1} << 34) - 1;  // where a picture is, how wide, of which kind and how large
    const std::uint64_t more = (tex0 & ~kPlace & ~kPalette) | kMoreTexture | std::uint64_t{kMoreWide / 64} << 14 | std::uint64_t{0x14} << 20 | std::uint64_t{9} << 26 | std::uint64_t{8} << 30;
    const auto shown_in = [&](More which, std::uint32_t like) { st64(kTex0 + which * 8, more | palette_of(like)); };
    shown_in(in_list, kLabels), shown_in(behind_list, kWords), shown_in(in_page, kRowNames);
    send_more();
    st64(kTex0, tex0), st64(kTex0 + 8, (tex0 & ~kPalette) | palette_of(kChoices)), st64(kTex0 + 16, (tex0 & ~kPalette) | palette_of(kChoicesLit));
}

// All weapons have their pictures on one sheet, 256 x 768, that the game sends to 0x3100 when it starts and never again. Our page lies on it, so from a visit
// to OPTIONS on the shafts and blades were dark, blue and gold until the program was started anew (reported on Discord with Ma Chao's spear), and the saved
// states had it with them. It is sent again when the menu has been left and after a state was loaded, between two pictures, from the disc like the first time.
constexpr std::uint32_t kFiles = 0x4B9AA0, kSheet = 0x619, kSheetPlace = 0x3100, kSheetWide = 256, kSheetHigh = 768;

void weapon_sheet() {
    constexpr std::uint32_t kPixels = kSheetWide * kSheetHigh;
    static std::vector<std::uint8_t> packet;
    if (packet.empty()) {
        const std::uint32_t sector = ld32(kFiles + kSheet * 8), size = ld32(kFiles + kSheet * 8 + 4);
        std::vector<std::uint8_t> file((size + disc::kSector - 1) / disc::kSector * disc::kSector);
        std::uint16_t head = 0, wide = 0, high = 0;
        if (size >= 64 && size < 0x100000 && disc::read(sector, static_cast<std::uint32_t>(file.size() / disc::kSector), file.data()) && !std::memcmp(file.data(), "TIM2", 4))
            std::memcpy(&head, file.data() + 28, 2), std::memcpy(&wide, file.data() + 36, 2), std::memcpy(&high, file.data() + 38, 2);
        if (wide != kSheetWide || high != kSheetHigh || 16u + head + kPixels > file.size()) {
            std::fprintf(stderr, "[empires] the sheet of the weapons is not where it should be (file %X: sector %u, %u bytes, %u x %u)\n", kSheet, sector, size, wide, high);
            return;
        }
        const auto add = [&](std::uint64_t low, std::uint64_t high_part) {
            const std::uint64_t q[2] = {low, high_part};
            packet.insert(packet.end(), reinterpret_cast<const std::uint8_t *>(q), reinterpret_cast<const std::uint8_t *>(q + 1) + 8);
        };
        constexpr std::uint64_t kLast = 1ull << 15, kRegisters = 1ull << 60, kImage = 2ull << 58;
        add(4 | kRegisters, 0xE);
        add(std::uint64_t{kSheetPlace} << 32 | std::uint64_t{kSheetWide / 64} << 48 | 0x13ull << 56, 0x50);  // to where, eight bits each
        add(0, 0x51), add(kSheetWide | std::uint64_t{kSheetHigh} << 32, 0x52), add(0, 0x53);
        add(kPixels / 16 | kImage, 0);
        packet.insert(packet.end(), file.begin() + 16 + head, file.begin() + 16 + head + kPixels);
        add(1 | kLast | kRegisters, 0xE), add(0, 0x3F);  // what was read of the old one is forgotten
    }
    gif::transfer(3, packet.data(), static_cast<std::uint32_t>(packet.size() / 16));
}

// ---------------------------------------------------------------- the eighth row of the list
constexpr std::uint32_t kListRow = 0x6AE060, kListBars = 7, kListNames = 14, kListIcons = 21;   // the row of the cursor; the first of each kind of entry of the list, seven of each, and 0 to 6 the large words
constexpr std::uint32_t kOthers = 95;       // three entries for the other row: the last of the button setup, whose page comes up later
constexpr int kRowHigh = 40;                 // from one row to the next
std::uint32_t entry(std::uint32_t k) { return kSprites + k * kSpriteSize; }
std::uint32_t kind(std::uint32_t k) { return kSpriteKinds + k * kKindSize; }

// What the seventh row is from now on. Only its name, icon and large word are others, and it stands a row lower
void seventh(bool samurai) {
    if ((ld32(kEighth) != 0) == samurai) return;
    st32(kEighth, samurai);
    const int by = samurai ? kRowHigh : -kRowHigh;
    for (const std::uint32_t k : {kListBars + 6, kListNames + 6, kListIcons + 6})
        for (const std::uint32_t y : {kind(k) + 4, entry(k) + 6}) st16(y, static_cast<std::uint16_t>(ld16(y) + by));
    const auto shows = [&](std::uint32_t k, std::uint32_t own, int line) {  // its own picture, or that of the game's seventh row
        st8(entry(k) + 2, static_cast<std::uint8_t>(samurai ? kOwnTexture + own : ld8(kind(k)))), st16(entry(k) + 14, static_cast<std::uint16_t>(samurai ? line : ld16(kind(k) + 12)));
    };
    shows(kListNames + 6, in_list, 0), shows(6, behind_list, 32);
    st16(entry(kListIcons + 6) + 14, static_cast<std::uint16_t>(samurai ? ld16(kind(kListIcons) + 12) : ld16(kind(kListIcons + 6) + 12)));  // the icon is that of GAME SETTINGS
}

// The other one of the two comes and goes as the rows around it do, 2 pictures later for each row that lies between it and the chosen one
void other_row(std::uint32_t state) {
    const std::uint32_t chosen = ld32(kListRow), far = 2 * ((chosen == 6 ? 7u : ld32(kEighth) ? 6u : 7u) - std::min(chosen, 6u)), before = ld32(kStateBefore);
    float there = 1;
    if (state == kListState) {
        st32(kOtherStep, 0);
        if (before < kListState) there = share(ld32(kCount), (before == kOurState || before == 3 ? 8 : 12) + std::min(far, 8u), 16);
    } else if (state < kListState) {
        const std::uint32_t step = ld32(kOtherStep);
        if (step > 24) return;
        st32(kOtherStep, step + 1);
        there = 1 - share(step, std::min(far, 8u), 16);
    }
    const bool samurai = !ld32(kEighth);
    const auto put_other = [&](std::uint32_t n, std::uint32_t like, bool comes_in, std::uint32_t picture, int line) {
        const std::uint32_t from = kind(like), to = entry(kOthers + n);
        st8(to, 0x80), st8(to + 1, 0x80), st8(to + 2, static_cast<std::uint8_t>(picture)), st8(to + 3, static_cast<std::uint8_t>(static_cast<float>(ld8(from + 1)) * there));
        for (std::uint32_t i = 0; i < 16; i += 2) st16(to + 4 + i, ld16(from + 2 + i));
        if (comes_in) st16(to + 4, static_cast<std::uint16_t>(ld16(from + 2) - static_cast<int>(300 * (1 - there))));
        st16(to + 6, static_cast<std::uint16_t>(ld16(from + 4) + (samurai ? kRowHigh : -kRowHigh))), st16(to + 14, static_cast<std::uint16_t>(line));
    };
    put_other(0, kListBars + 6, false, ld8(kind(kListBars + 6)), ld16(kind(kListBars + 6) + 12));
    put_other(1, kListNames + 6, true, samurai ? kOwnTexture + in_list : ld8(kind(kListNames + 6)), samurai ? 0 : ld16(kind(kListNames + 6) + 12));
    put_other(2, kListIcons + 6, true, ld8(kind(kListIcons + 6)), ld16(kind(samurai ? kListIcons : kListIcons + 6) + 12));
    if (there == 0)  // the page of the button setup finds its entries as they were
        for (std::uint32_t k = kOthers; k < kOthers + 3; ++k) {
            st8(entry(k) + 2, ld8(kind(k)));
            for (std::uint32_t i = 0; i < 16; i += 2) st16(entry(k) + 4 + i, ld16(kind(k) + 2 + i));
        }
}

// Before the game's list looks at the buttons: from the row above, from below the last and back
void eighth_buttons(const Cpu &c) {
    if (ld32(kCount) < ld32(kCountTo) || ld32(kPressed) & kTriangle) return;
    const std::uint32_t repeated = ld32(kRepeated), chosen = ld32(kListRow);
    const bool up = repeated & kUp, down = !up && repeated & kDown, samurai = ld32(kEighth) != 0;
    if (chosen == 0 && up) seventh(true);  // the game goes to its last row now
    else if (chosen == 5 && down) seventh(false);
    else if (chosen == 6 && (samurai ? up : down)) {
        seventh(!samurai), play(c, kMoved);
        for (const std::uint32_t at : {kHeld, kPressed, kRepeated}) st32(at, ld32(at) & ~(kUp | kDown | kCross));
    }
}

// A state saved by an older build inside this menu brings that build's lettering along
void renew(const Cpu &c) {
    if (!here_now() || ld32(kReady) != kMagic || ld32(kFile + 4) == kVersion) return;
    if (!load_file()) return;
    std::fprintf(stderr, "[graphics] the loaded state is from an older build: the lettering of its menu was renewed\n");
    st32(kPhase, closed), st32(kGuests, 0), st32(kEighth, 0);
    make_room(), send_picture(c);
}

}  // namespace

// 0x6A51F0: the menu's pictures are in memory and about to be sent to video memory
std::uint32_t option_pictures(Cpu &) {
    if (!here_now()) return 0;
    st32(kReady, 0), st32(kPhase, closed), st32(kGuests, 0), st32(kMiscWait, 0), st32(kEighth, 0), st32(kOtherStep, 0);
    if (ld32(ld32(kArchive)) != kPictures) return 0;
    if (!load_file()) {
        std::fprintf(stderr, "[graphics] no menu_emp.bin of version %u in %s: no GRAPHICS in Empires' OPTIONS\n", kVersion, g_options.game_dir.c_str());
        return 0;
    }
    if (replace_row(kLabels, 0) && replace_row(kWords, 1) && replace_row(kIcons, 2)) st32(kReady, kMagic), make_room();
    return 0;
}

// 0x6A53BC: they are there
std::uint32_t option_pictures_sent(Cpu &c) {
    if (ready()) send_picture(c);
    return 0;
}

// 0x6A8160: the list begins
std::uint32_t option_list(Cpu &) {
    if (ready()) st32(kSevenRows, 1);
    return 0;
}

// 0x6A77B8, every frame of the menu. v0: its state
static std::uint32_t page_frame(Cpu &c) {
    if (ld32(kPhase) == closed) {
        guests(c, c.r[2].w[0]);
        if (c.r[2].w[0] != kOurState) return 0;
        const std::uint32_t wait = ld32(kMiscWait);
        if (wait > 1) return st32(kMiscWait, wait - 1), 0;
        st32(kPhase, open), st32(kStep, 0), st32(kRow, static_cast<std::uint32_t>(wait ? graphics::first_of(graphics::kMisc) : ld32(kEighth) ? graphics::first_of(graphics::kSamurai) : 0));
        st32(kCount, 0), st32(kCountTo, kOpened);
    } else if (ld32(kPhase) == open) {
        if (ld32(kStep) < kOpened) {
            st32(kStep, ld32(kStep) + 1);
            if (ld32(kStep) == kOpened) glow_from(1, 0xFF), hint(c, static_cast<int>(ld32(kRow)));
        } else {
            buttons(c);
        }
    } else {
        st32(kStep, ld32(kStep) + 1);
        if (ld32(kStep) >= kClosed) {
            st32(kPhase, closed);
            st8(kFrames, 0);
            give_back(0, 2 * graphics::kMostRows, 0), give_back_lines(), give_back_line(kShortLine), give_back_line(kOtherLine), st8(kBoxes + kListEntry * kFrameSize, 0);
            if (ld32(kMiscWait)) {  // it was MISCELLANEOUS: GAME SETTINGS comes up again
                st32(kMiscWait, 0);
                Guest w(c);
                w.arg(0, 0), w.call(kSetState);
                Guest(c).call(kSettingsOpen);
            }
            return 0;
        }
    }
    show(c);
    return 0;
}
std::uint32_t option_frame(Cpu &c) {
    renew(c);
    if (!ready()) return 0;
    const std::uint32_t state = c.r[2].w[0];
    const bool eight = graphics::samurai_section();
    if (eight && state == kListState) eighth_buttons(c);
    const std::uint32_t to = page_frame(c);
    if (eight) other_row(state);
    return to;
}

// 0x6A5638: v0 is four times the letters of the two texts, which the room for them is measured by. The breaks between the rows of the list of resolutions are no letters
// that are drawn: what is kept for them stays unwritten, and the card draws whatever lies there.
std::uint32_t option_letters(Cpu &c) {
    if (!ready() || !screens::is_open()) return 0;
    int breaks = 0;
    for (std::uint32_t line = 0; line < 2; ++line)
        if (ld8(kLines + line * kLineSize))
            for (std::uint32_t at = kLines + line * kLineSize + 6; ld8(at); ++at) breaks += ld8(at) == 10;
    c.r[2].sd[0] = static_cast<std::int32_t>(c.r[2].w[0]) - 4 * breaks;
    return 0;
}

// 0x6A5930: jal 0x1325C0, one of the menu's pictures is drawn. s4 its entry, a1 its TEX0
std::uint32_t option_sprite(Cpu &c) {
    const std::uint32_t picture = ld8(c.r[20].w[0] + 2);
    if (picture >= kOwnTexture && picture < kOwnTexture + kOwnTextures && ready()) c.r[5].sd[0] = static_cast<std::int64_t>(ld64(kTex0 + 8 * (picture - kOwnTexture)));
    return 0;
}

namespace {
bool g_sheet_wanted = false, g_in_menu = false;
}

void sheet_forget() { g_sheet_wanted = true; }

void sheet_every_frame() {
    const bool here = here_now();
    if (g_in_menu && !here) g_sheet_wanted = true;
    g_in_menu = here;
    if (g_sheet_wanted && !here) g_sheet_wanted = false, weapon_sheet();
}

}  // namespace dw4ce::empires
