// The main menu of the Complete Edition: Xtreme Legends' own, with everything of the three games in it.
//
// Dynasty Warriors 4: MUSOU MODE and FREE MODE come into the menu once LOAD ORIGINAL has been chosen. All that choice does is look whether the
// disc of the original is in the drive; the modes themselves are on the disc of Xtreme Legends. With both discs at hand there is nothing to
// ask, so the menu has them from the start and LOAD ORIGINAL goes.
//
// Empires: one more entry, EMPIRE MODE, below XTREME MODE. It starts the other program (dw4ce.hpp) and the menu waits meanwhile. Its words are
// put together here, out of the letters of the menu's own picture, and take the place of the entry that is not in the list.
//
// EXIT GAME is the last entry (the owner, 2026-12-31): the program ends as when its window is closed.

#include "dw4ce.hpp"
#include "dw4ce_guards.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace dw4ce::main_menu {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kListDone = ENTER(0x1F54F0);  // the list is made and the place of the cursor known
constexpr std::uint32_t kNextMode = ENTER(0x12E2C0);  // of the main loop, which goes from mode to mode

constexpr std::uint32_t kOriginalLoaded = 0x363014;                   // LOAD ORIGINAL has found the disc
constexpr std::uint32_t kPictures = 0x362C74;                         // pointer to the pictures of the menu
constexpr std::uint32_t kEntries = 0xD180, kCursor = 0xD188, kKinds = 0xD190;  // in the menu's work area: how many, where the cursor starts, which
constexpr std::uint32_t kModes = 0x31B590;                            // the mode of every kind of entry
constexpr std::uint32_t kMusou = 0, kLoadOriginal = 8, kXtreme = 10;  // kinds of entries
constexpr std::uint32_t kDw2 = 11, kFreeMode = 5;                     // DW2 MODE is a kind of its own: Free Mode, with the timeline (dw4ce_dw2_page.cpp)
constexpr std::uint32_t kExit = 12, kExitMode = 0x14;                 // EXIT GAME; the game's table of modes has no place for this kind (exit_chosen)
constexpr std::uint32_t kExitWord = 0xD1C4, kWorkArea = 0xD1D0;       // in the work area, 16 bytes larger than the game makes it: there can be thirteen entries
constexpr std::uint32_t kEmpireMode = 0x13;                           // a mode the main loop does not know: it goes back to the menu

// DW4_OLD_MENU=1: the menu as it was before, for the recordings of button presses made then
bool as_before() {
    static const char *v = std::getenv("DW4_OLD_MENU");
    return v && *v == '1';
}

// ---------------------------------------------------------------- the words
constexpr int kW = 384, kH = 80, kBase = 60;       // a label, and the row its letters stand on
constexpr int kLabelsPicture = 7;                  // the labels' number among the menu's pictures
constexpr int kXtremeRow = 10, kEncyclopediaRow = 5, kLoadRow = 8, kLegendRow = 9;

using Mask = std::vector<float>;  // a label's size, how much of each point the letters cover
struct Label {
    std::uint32_t pixels = 0;
    std::array<std::array<float, 4>, 256> palette{};
};
struct Letter {
    Mask mask;
    int width = 0;
};
constexpr int kLeft = 20;  // of a letter in its mask

float &at(Mask &m, int x, int y) { return m[static_cast<std::size_t>(y * kW + x)]; }
float get(const Mask &m, int x, int y) { return x >= 0 && x < kW && y >= 0 && y < kH ? m[static_cast<std::size_t>(y * kW + x)] : 0.0f; }

// The picture with the menu's words: eleven labels below one another
bool find_labels(Label &out) {
    const std::uint32_t archive = ld32(kPictures);
    if (!archive || archive >= 0x02000000) return false;
    const std::uint32_t count = ld32(archive);
    if (count <= kLabelsPicture || count > 1000) return false;
    std::uint32_t p = archive + ((4 + 4 * count + 15) & ~15u);
    for (int k = 0; k < kLabelsPicture; ++k) p += ld32(archive + 4 + 4 * static_cast<std::uint32_t>(k)) * 16;
    if (p >= 0x01F00000 || ld32(p) != 0x324D4954u) return false;  // "TIM2"
    const std::uint32_t image = ld32(p + 24), header = ld32(p + 28) & 0xFFFF, size = ld32(p + 36);
    if (size != (kW | 880u << 16) || (ld32(p + 32) >> 24) != 5 || image != kW * 880u) return false;
    out.pixels = p + 16 + header;
    for (std::uint32_t k = 0; k < 256; ++k) {
        const std::uint32_t v = ld32(out.pixels + image + 4 * ((k & 0xE7) | ((k & 8) << 1) | ((k & 16) >> 1)));
        for (int i = 0; i < 4; ++i) out.palette[k][static_cast<std::size_t>(i)] = static_cast<float>(v >> (8 * i) & 0xFF);
    }
    return true;
}

const std::array<float, 4> &colour(const Label &l, int row, int x, int y) {
    return l.palette[ld8(l.pixels + static_cast<std::uint32_t>((row * kH + y) * kW + x))];
}

// The bright part of a label's letters; its outline is a dark grey, 51
Mask bright(const Label &l, int row) {
    Mask m(kW * kH);
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const auto &c = colour(l, row, x, y);
            if (c[3] > 120) at(m, x, y) = std::clamp((c[0] - 51.0f) / 99.0f, 0.0f, 1.0f);
        }
    return m;
}

// One letter: what lies between two lines that lean as the lettering does
Letter cut(const Mask &from, int first, int last, float lean, int base) {
    Letter l{Mask(kW * kH), last - first + 1};
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const float u = static_cast<float>(x) + static_cast<float>(y - base) * lean;
            if (u < static_cast<float>(first) - 1 || u > static_cast<float>(last) + 1) continue;
            const int to_x = x - first + kLeft, to_y = y + kBase - base;
            if (to_x >= 0 && to_y >= 0 && to_y < kH) at(l.mask, to_x, to_y) = get(from, x, y);
        }
    return l;
}

// The same letter taller (about the row it stands on) and leaning more
Letter reshaped(const Letter &l, float taller, float lean) {
    Letter out{Mask(kW * kH), l.width};
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < 100; ++x) {
            const float sy = kBase - static_cast<float>(kBase - y) / taller, sx = static_cast<float>(x) - static_cast<float>(kBase - y) * lean;
            const int y0 = static_cast<int>(std::floor(sy)), x0 = static_cast<int>(std::floor(sx));
            const float fy = sy - static_cast<float>(y0), fx = sx - static_cast<float>(x0);
            at(out.mask, x, y) = (1 - fy) * ((1 - fx) * get(l.mask, x0, y0) + fx * get(l.mask, x0 + 1, y0)) +
                                 fy * ((1 - fx) * get(l.mask, x0, y0 + 1) + fx * get(l.mask, x0 + 1, y0 + 1));
        }
    return out;
}

// One point wider to both sides: the lettering of ENCYCLOPEDIA is thinner than that of XTREME MODE
Letter bolder(const Letter &l) {
    Letter out{l.mask, l.width + 2};
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) at(out.mask, x, y) = std::max({get(l.mask, x - 1, y), get(l.mask, x, y), get(l.mask, x + 1, y)});
    return out;
}

// A word and MODE as the labels are: the letters shaded by row, a grey line around them, a soft shadow to the lower right. `middle`: how far MODE moves
constexpr int kNoMode = 1000;  // as `middle`: the letters alone, in the middle of the label
std::vector<std::uint8_t> lettered(const Label &l, const Mask &xtreme, const std::vector<Letter> &letters, int middle);
std::vector<std::uint8_t> empire_mode(const Label &l) {
    const Mask xtreme = bright(l, kXtremeRow);
    return lettered(l, xtreme, {
        cut(xtreme, 180, 207, 0.2f, 60),                                                    // E
        cut(xtreme, 136, 177, 0.2f, 60),                                                    // M
        reshaped(bolder(cut(bright(l, kEncyclopediaRow), 227, 253, 0.17f, 59)), 1, 0.03f),  // P
        reshaped(cut(bright(l, kLoadRow), 261, 275, 0.16f, 60), 33.0f / 31.0f, 0.04f),      // I
        cut(xtreme, 74, 105, 0.2f, 60),                                                     // R
        cut(xtreme, 106, 133, 0.2f, 60),                                                    // E
    }, -4);  // the word is shorter than XTREME: the label moves to the middle again
}

// A letter turned half round about its own middle: an M is a W then
Letter upside_down(const Letter &l) {
    Letter out{Mask(kW * kH), l.width};
    for (int y = 28; y <= kBase; ++y)
        for (int x = 0; x < 100; ++x)
            if (const int fx = 2 * kLeft + l.width - 1 + 6 - x; fx >= 0 && fx < kW) at(out.mask, x, y) = get(l.mask, fx, 28 + kBase - y);
    return out;
}
// The menu's lettering has no numbers: a 2 in its way, thick and thin and leaning, 32 rows high
Letter two() {
    Letter out{Mask(kW * kH), 27};
    const auto inside = [](float u, float v) {  // u 0 to 27, v 0 (its top) to 32
        const auto round = [&](float x, float y, float rx, float ry) { return (u - x) * (u - x) / (rx * rx) + (v - y) * (v - y) / (ry * ry) <= 1; };
        if (round(6.5f, 8.8f, 4.0f, 4.0f)) return true;                                             // the drop its bow begins with
        if (round(13.5f, 9.8f, 11.5f, 9.8f) && !round(11.2f, 10.6f, 5.6f, 8.4f) && (v < 9 || u > 14) && v < 17.5f) return true;  // the bow
        const float t = (v - 12) / 15;                                                              // the stroke down to the left
        if (t >= 0 && t <= 1 && u >= 17.0f - 15.5f * t && u <= 24.6f - 17.6f * t) return true;
        if (v >= 25.2f && u >= 1.0f && u <= 25.0f && v <= 32) return true;                          // the foot
        return v >= 20.5f && v <= 32 && u >= 25.6f - (v - 20.5f) * 0.55f && u <= 27.2f;              // and its end
    };
    for (int y = 28; y < kBase; ++y)
        for (int x = 0; x < 100; ++x) {
            int n = 0;
            for (int i = 0; i < 16; ++i) {
                const float fx = static_cast<float>(x) + (static_cast<float>(i % 4) + 0.5f) / 4, fy = static_cast<float>(y) + (static_cast<float>(i / 4) + 0.5f) / 4;
                n += inside(fx - kLeft + (fy - kBase) * 0.2f, fy - 28);
            }
            at(out.mask, x, y) = static_cast<float>(n) / 16;
        }
    return out;
}
std::vector<std::uint8_t> dw2_mode(const Label &l) {
    const Mask xtreme = bright(l, kXtremeRow);
    return lettered(l, xtreme, {cut(xtreme, 302, 335, 0.2f, 60), upside_down(cut(xtreme, 136, 177, 0.2f, 60)), two()}, -44);
}

std::vector<std::uint8_t> exit_game(const Label &l) {
    const Mask xtreme = bright(l, kXtremeRow), load = bright(l, kLoadRow);
    return lettered(l, xtreme, {
        cut(xtreme, 180, 207, 0.2f, 60),                                    // E
        cut(xtreme, 11, 41, 0.17f, 60),                                     // X
        reshaped(cut(load, 261, 275, 0.16f, 60), 33.0f / 31.0f, 0.04f),     // I
        cut(xtreme, 43, 71, 0.17f, 60),                                     // T
        Letter{Mask(kW * kH), 8},
        cut(bright(l, kLegendRow), 71, 103, 0.2f, 60),                      // G
        reshaped(cut(load, 69, 100, 0.2f, 60), 33.0f / 31.0f, 0),          // A
        cut(xtreme, 136, 177, 0.2f, 60),                                    // M
        cut(xtreme, 180, 207, 0.2f, 60),                                    // E
    }, kNoMode);
}

std::vector<std::uint8_t> lettered(const Label &l, const Mask &xtreme, const std::vector<Letter> &letters, int kMiddle) {
    constexpr int kGap = 3;
    Mask fill(kW * kH);
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
            if (kMiddle != kNoMode && static_cast<float>(x) + static_cast<float>(y - kBase) * 0.2f >= 215 && x + kMiddle >= 0) at(fill, x + kMiddle, y) = get(xtreme, x, y);  // MODE
    int x = 208 + kMiddle;
    for (const Letter &k : letters) x -= k.width;
    x -= kGap * (static_cast<int>(letters.size()) - 1);
    if (kMiddle == kNoMode) x = (kW - (208 + kMiddle - x)) / 2;
    for (const Letter &k : letters) {
        for (int y = 0; y < kH; ++y)
            for (int i = 0; i < 100; ++i)
                if (const int to = x + i - kLeft; to >= 0 && to < kW) at(fill, to, y) = std::max(get(fill, to, y), get(k.mask, i, y));
        x += k.width + kGap;
    }

    // the shade of every row: XTREME MODE's
    std::array<std::array<float, 3>, kH> shade{};
    int known = -1;
    for (int y = 0; y < kH; ++y) {
        std::array<float, 3> sum{};
        int n = 0;
        for (int i = 0; i < kW; ++i)
            if (get(xtreme, i, y) >= 1) {
                const auto &c = colour(l, kXtremeRow, i, y);
                for (std::size_t k = 0; k < 3; ++k) sum[k] += c[k];
                ++n;
            }
        if (n > 4) {
            for (std::size_t k = 0; k < 3; ++k) shade[static_cast<std::size_t>(y)][k] = sum[k] / static_cast<float>(n);
            for (int up = known < 0 ? y - 1 : known; known < 0 && up >= 0; --up) shade[static_cast<std::size_t>(up)] = shade[static_cast<std::size_t>(y)];
            known = y;
        } else if (known >= 0) shade[static_cast<std::size_t>(y)] = shade[static_cast<std::size_t>(y - 1)];
    }

    // the line: everything within four points of a letter
    Mask line(kW * kH), across(kW * kH), soft(kW * kH);
    for (int y = 0; y < kH; ++y)
        for (int i = 0; i < kW; ++i) {
            float distance = 99;
            for (int dy = -6; dy <= 6; ++dy)
                for (int dx = -6; dx <= 6; ++dx)
                    if (const float v = get(fill, i + dx, y + dy); v > 0) distance = std::min(distance, std::hypot(static_cast<float>(dx), static_cast<float>(dy)) - (v - 0.5f));
            at(line, i, y) = std::clamp(4.5f - distance, 0.0f, 1.0f);
        }
    float weights[15], total = 0;
    for (int k = -7; k <= 7; ++k) total += weights[k + 7] = std::exp(-static_cast<float>(k * k) / 8.0f);
    for (int y = 0; y < kH; ++y)
        for (int i = 0; i < kW; ++i)
            for (int k = -7; k <= 7; ++k) at(across, i, y) += get(line, i + k, y) * weights[k + 7] / total;
    for (int y = 0; y < kH; ++y)
        for (int i = 0; i < kW; ++i)
            for (int k = -7; k <= 7; ++k) at(soft, i, y) += get(across, i, y + k) * weights[k + 7] / total;

    // every point in the nearest colour the picture has
    std::vector<std::uint8_t> out(kW * kH);
    for (int y = 0; y < kH; ++y)
        for (int i = 0; i < kW; ++i) {
            const float solid = get(line, i, y), v = get(fill, i, y), alpha = (solid + (1 - solid) * 0.6f * get(soft, i - 3, y - 6)) * 128;
            float want[4] = {0, 0, 0, alpha * 2};
            for (std::size_t k = 0; k < 3 && solid > 0; ++k) want[k] = (51 * (1 - v) + shade[static_cast<std::size_t>(y)][k] * v) * alpha / 128;
            float best = 1e30f;
            for (std::size_t p = 0; p < 256; ++p) {
                const auto &c = l.palette[p];
                float d = (c[3] * 2 - want[3]) * (c[3] * 2 - want[3]);
                for (std::size_t k = 0; k < 3; ++k) d += (c[k] * c[3] / 128 - want[k]) * (c[k] * c[3] / 128 - want[k]);
                if (d < best) best = d, out[static_cast<std::size_t>(y * kW + i)] = static_cast<std::uint8_t>(p);
            }
        }
    return out;
}

// Writes the words over a label the list does not use. The game reads the pictures anew every time it goes to its menu.
bool write_words(std::uint32_t kind) {
    Label labels;
    if (!find_labels(labels)) {
        std::fprintf(stderr, "[menu] the pictures of the main menu are not the ones expected: no EMPIRE MODE\n");
        return false;
    }
    static const std::vector<std::uint8_t> words = empire_mode(labels);
    for (std::uint32_t i = 0; i < words.size(); ++i) st8(labels.pixels + kind * kW * kH + i, words[i]);
    return true;
}

// DW2 MODE and EXIT GAME have a picture of their own: the menu's has eleven rows and all of them can be needed. A label's words are 52 rows high, so
// two fit into 128, which is what the card's memory has room for (six pages); the rows between and the last one stay empty, what lies beyond is held there.
constexpr std::uint32_t kBlock = own::kDw2.at + 0x400, kTim = own::kDw2.at + 0x2000;
constexpr int kSheetH = 128, kBetween = 75, kExitDown = 53;  // the row of the picture that is row 0 of EXIT GAME's label
struct {
    bool words = false, sent = false;
} g_sheet;
bool g_was_dw2 = false;  // the cursor stood on it
bool sheet_words() {
    Label labels;
    if (!find_labels(labels)) return false;
    static const std::vector<std::uint8_t> dw2 = dw2_mode(labels), leave = exit_game(labels);
    const std::uint32_t archive = ld32(kPictures);
    std::uint32_t p = archive + ((4 + 4 * ld32(archive) + 15) & ~15u);
    for (int k = 0; k < kLabelsPicture; ++k) p += ld32(archive + 4 + 4 * static_cast<std::uint32_t>(k)) * 16;
    const std::uint32_t head = labels.pixels - p, image = ld32(p + 24), cluts = ld32(p + 20), size = kW * kSheetH;
    if (kTim + head + size + cluts > own::kDw2.end || head > 256) return false;
    for (std::uint32_t i = 0; i < head; i += 4) st32(kTim + i, ld32(p + i));
    st32(kTim + 16, head - 16 + size + cluts), st32(kTim + 24, size), st32(kTim + 36, kW | static_cast<std::uint32_t>(kSheetH) << 16);
    for (int y = 0; y < kSheetH; ++y)
        for (int x = 0; x < kW; ++x) {
            const bool empty = y == kBetween || y == kSheetH - 1;
            const std::vector<std::uint8_t> &from = y < kBetween ? dw2 : leave;
            st8(kTim + head + static_cast<std::uint32_t>(y * kW + x), empty ? dw2[0] : from[static_cast<std::size_t>((y < kBetween ? y : y - kExitDown) * kW + x)]);
        }
    for (std::uint32_t i = 0; i < cluts; i += 4) st32(kTim + head + size + i, ld32(labels.pixels + image + i));
    return true;
}

}  // namespace

// 0x12E0F0: the first mode, three films with the logos. s0: whether they were cut short, which leads straight to the menu, without the opening too.
// The owner wants to be in the menu at once; the opening is still in OPTION. DW4_INTRO=1: with them, for recordings of button presses made before.
std::uint32_t logos(Cpu &c) {
    static const char *v = std::getenv("DW4_INTRO");
    if (!complete_edition() || chosen().original || (v && *v == '1') || as_before()) return 0;
    c.r[16].sd[0] = 1;
    return ENTER(0x12E138);
}

// 0x1F5140, before the menu asks whether the original is loaded
std::uint32_t original_loaded(Cpu &c) {
    battle_is_over();
    edited::main_menu(c);
    guards::main_menu();
    unique::now();
    dw2::forget(), dw2::chosen_in_menu(false);
    if (complete_edition() && !as_before()) st32(kOriginalLoaded, 1);
    return 0;
}

// 0x1F53E0: the kinds of the entries are listed. s0: the menu's work area, s1: how many there are, s3: the mode the game comes back from.
static std::uint32_t with_empires(Cpu &c);
static std::uint32_t with_dw2(Cpu &c) {
    if (!dw2::there()) return with_empires(c);
    const std::uint32_t before = c.r[17].w[0], menu = c.r[16].w[0], kinds = menu + kKinds, done = with_empires(c), n = c.r[17].w[0];
    // behind FREE MODE. With a battle to go on with and EMPIRE MODE there are twelve, exactly as many as there is room for
    std::uint32_t place = n;
    for (std::uint32_t i = 0; i < n; ++i)
        if (ld32(kinds + 4 * i) == kMusou + 1) place = i + 1;
    if (before < 2 || n > 11 || place == n || !g_sheet.words) return done;
    st32(kModes + 4 * kDw2, kFreeMode);
    for (std::uint32_t i = n; i > place; --i) st32(kinds + 4 * i, ld32(kinds + 4 * (i - 1)));
    st32(kinds + 4 * place, kDw2);
    c.r[17].sd[0] = static_cast<std::int32_t>(n + 1);
    // where the cursor stands: Free Mode's place is found first, so ours is said here
    const bool back = g_was_dw2 && c.r[19].w[0] == kFreeMode && ld32(kinds) != 7;  // (with a battle to go on with, the game chooses CONTINUE)
    if (!done && !back) return 0;
    st32(menu + kEntries, n + 1);
    st32(menu + kCursor, back ? place : ld32(menu + kCursor) + (ld32(menu + kCursor) >= place ? 1 : 0));
    return kListDone;
}

std::uint32_t entries_made(Cpu &c) {
    g_sheet = {};
    if (as_before()) return 0;
    g_sheet.words = sheet_words();  // before EMPIRE MODE is written over LOAD ORIGINAL, whose letters it needs
    const std::uint32_t done = with_dw2(c), menu = c.r[16].w[0], n = c.r[17].w[0];
    if (!g_sheet.words || n < 2 || n > 12) return done;
    st32(menu + kKinds + 4 * n, kExit), st32(menu + kExitWord, kExitMode);
    c.r[17].sd[0] = static_cast<std::int32_t>(n + 1);
    if (done) st32(menu + kEntries, n + 1);
    return done;
}

// 0x1F5004: the menu's work area is asked for, a1 bytes
std::uint32_t work_area(Cpu &c) {
    if (c.r[5].w[0] < kWorkArea) c.r[5].sd[0] = kWorkArea;
    return 0;
}

// 0x1F55E0: entry s2 was chosen, v0: where its mode stands
std::uint32_t exit_chosen(Cpu &c) {
    const std::uint32_t menu = c.r[16].w[0];
    if (g_sheet.words && ld32(menu + kKinds + 4 * c.r[18].w[0]) == kExit) c.r[2].sd[0] = static_cast<std::int32_t>(menu + kExitWord);
    return 0;
}

// 0x1F6C30, right behind the drawing of the labels: ours have a picture of their own, and their places in the drawing list are told so
std::uint32_t labels_drawn(Cpu &c) {
    if (!g_sheet.words) return 0;
    const std::uint32_t menu = ld32(0x362C7C), n = ld32(menu + kEntries), at = ld32(menu + 0xFF4);
    if (!n || n > 13) return 0;
    const bool ours = ld32(menu + kKinds + 4 * (at % n)) == kDw2;
    g_was_dw2 = ours, dw2::chosen_in_menu(ours);
    if (!g_sheet.sent) {  // the way into the card's memory, behind everything the menu has there
        std::uint32_t place = 0, colours = 0;
        Guest g(c);
        for (std::uint32_t i = 0; i < 96; ++i) {
            const std::uint32_t block = menu + 0x5980 + i * 0x140;
            g.arg(0, block), g.arg(1, 1), place = std::max(place, g.call(0x133060));
            g.arg(0, block), g.arg(1, 1), colours = std::max(colours, g.call(0x133020));
        }
        g_sheet.sent = true, place = std::max(place, 0x2E40u);  // from 0x2F00 on the pictures of all menus lie, with their colours at 0x3CC0
        std::fprintf(stderr, "[menu] DW2 MODE and EXIT GAME: their labels lie at %X, colours at %X of the card's memory\n", place, colours);
        for (std::uint32_t i = 0; i < 0x140; i += 8) st64(kBlock + i, 0);
        g.arg(0, kBlock), g.arg(1, kTim), g.arg(2, place), g.arg(3, colours), g.call(0x133240);
    }
    draw::upload(kBlock);
    for (std::uint32_t i = 0; i < 10; ++i) {
        const std::uint32_t slot = menu + 0x370 + (ld32(draw::kBuffer) & 1) * 0x640 + 0xA0 + i * 0x90;
        const std::uint32_t kind = ld32(menu + kKinds + 4 * ((at + n + 6 - i) % n));
        const bool leave = kind == kExit, this_one = kind == kDw2 || leave;
        st64(slot + 0x58, ld64((this_one ? kBlock : menu + 0x5C00) + 0x110));  // the game says once which picture it is
        if (!this_one) continue;
        const std::uint64_t down = leave ? kExitDown : 0, first = leave ? kBetween : 0, last = leave ? kSheetH - 1 : kBetween;
        st64(slot + 0x60, 10 | 383ull << 14 | first << 24 | last << 34);
        st64(slot + 0x70, 8 | (down * 16 + 8) << 16), st64(slot + 0x80, (384 * 16 + 8) | ((down + 80) * 16 + 8) << 16);
    }
    return 0;
}

static std::uint32_t with_empires(Cpu &c) {
    if (!has_empires()) return 0;
    const std::uint32_t menu = c.r[16].w[0], n = c.r[17].w[0], kinds = menu + kKinds;
    if (n < 2 || n > 10) return 0;
    std::uint32_t xtreme = n;
    bool original = false;
    for (std::uint32_t i = 0; i < n; ++i) {
        if (ld32(kinds + 4 * i) == kXtreme) xtreme = i;
        if (ld32(kinds + 4 * i) == kMusou) original = true;
    }
    const std::uint32_t kind = original ? kLoadOriginal : kMusou, place = xtreme + 1;
    if (xtreme == n || !write_words(kind)) return 0;
    st32(kModes + 4 * kind, kEmpireMode);
    // With a battle to go on with there are eleven, and the last one, OPTION, stands where the game has noted that the original is loaded
    // (0xD1B8). It only asks whether that is zero, which OPTION's number is not.
    for (std::uint32_t i = n; i > place; --i) st32(kinds + 4 * i, ld32(kinds + 4 * (i - 1)));
    st32(kinds + 4 * place, kind);
    c.r[17].sd[0] = static_cast<std::int32_t>(n + 1);
    if (c.r[19].w[0] != kEmpireMode) return 0;
    st32(menu + kEntries, n + 1);
    st32(menu + kCursor, place);
    return kListDone;
}

// 0x12E2B8 in the main loop: the menu gave back a mode it does not know (s3). It goes back to the menu, which waits until Empires is left.
std::uint32_t unknown_mode(Cpu &c) {
    if (c.r[19].w[0] == kExitMode && g_sheet.words) {
        std::fprintf(stderr, "[menu] EXIT GAME: the memory card is written, the program ends\n");
        flush_memory_card();
        halt("EXIT GAME was chosen");
        return kNextMode;
    }
    if (c.r[19].w[0] != kEmpireMode || !has_empires()) return 0;
    start_empires();
    return kNextMode;  // without forgetting where it comes from: the cursor stands on EMPIRE MODE again
}

}  // namespace dw4ce::main_menu
