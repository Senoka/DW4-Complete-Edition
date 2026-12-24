// Dynasty Warriors 4 Complete Edition: BUTTONS (GRAPHICS). Both games draw the buttons of the pad out of one picture they send to graphics memory when they start
// (frames, numbers and small things, 1024 x 256 with 16 colours, at 0x39C0), each button with a palette of its own. With XBOX those cells and palettes are
// changed on their way there (ps2/video.hpp, watch_pictures) into the ones of an Xbox controller, drawn by mods/draw_icons.py; with PS2 they stay.
#include "dw4ce.hpp"
#include "ps2/video.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>

namespace dw4ce::icons {
namespace {

constexpr int kIcons = 10, kTall = 20, kWide = 1024;
constexpr std::uint32_t kPicture = 0x39C0;
struct Icon {
    const char *name;
    int width;
    const char *dots;
    std::uint32_t colours[16];
};
constexpr Icon kXbox[kIcons] = {
#include "dw4ce_icons.inc"
};
// Where they are: circle, cross, triangle, square, L1, L2, R1, R2, START, SELECT
struct Cell { std::int16_t x, y; std::uint16_t palette; };
struct Game {
    const char *name;
    std::uint32_t hash;  // of the cells as the game sends them: any other picture is left alone
    Cell cells[kIcons];
};
constexpr Game kGames[2] = {
    {"Xtreme Legends", 0x0A80D76C, {{448, 96, 0x3F2F}, {468, 96, 0x3F30}, {488, 96, 0x3F31}, {508, 96, 0x3F32}, {588, 96, 0x3F36}, {448, 116, 0x3F37}, {468, 116, 0x3F38}, {488, 116, 0x3F39}, {508, 116, 0x3F3A}, {548, 116, 0x3F3B}}},
    {"Empires", 0xB0F87ADA, {{288, 76, 0x3F25}, {308, 76, 0x3F26}, {328, 76, 0x3F27}, {348, 76, 0x3F28}, {428, 76, 0x3F2C}, {448, 76, 0x3F2D}, {468, 76, 0x3F2E}, {488, 76, 0x3F2F}, {508, 76, 0x3F30}, {548, 76, 0x3F31}}},
};

std::atomic<bool> g_xbox{false};
// The drawing thread's own from here on
const Game *g_game = nullptr;
struct Kept {  // the games' own, for a state that was saved with the others in it
    bool cells = false, colours[kIcons] = {};
    std::uint8_t dots[kIcons][40 * kTall] = {};
    std::uint32_t palettes[kIcons][16] = {};
};
Kept g_kept[2];

int dot(const std::uint8_t *picture, int x, int y) { return picture[(y * kWide + x) / 2] >> (x & 1) * 4 & 15; }
void put(std::uint8_t *picture, int x, int y, int v) {
    std::uint8_t &b = picture[(y * kWide + x) / 2];
    b = static_cast<std::uint8_t>(x & 1 ? (b & 0x0F) | v << 4 : (b & 0xF0) | v);
}
int drawn(int icon, int at) {
    const char c = kXbox[icon].dots[at];
    return c <= '9' ? c - '0' : c - 'A' + 10;
}

template <class F> void each(const Game &g, F &&f) {
    for (int i = 0; i < kIcons; ++i)
        for (int y = 0, at = 0; y < kTall; ++y)
            for (int x = 0; x < kXbox[i].width; ++x, ++at) f(i, at, g.cells[i].x + x, g.cells[i].y + y);
}

void picture(std::uint8_t *bytes) {
    g_game = nullptr;
    for (int k = 0; k < 2; ++k) {
        const Game &g = kGames[k];
        std::uint32_t hash = 2166136261u;
        bool ours = true;
        each(g, [&](int i, int at, int x, int y) {
            const int v = dot(bytes, x, y);
            hash = (hash ^ static_cast<std::uint32_t>(v)) * 16777619u;
            ours &= v == drawn(i, at);
        });
        if (hash == g.hash) {
            each(g, [&](int i, int at, int x, int y) { g_kept[k].dots[i][at] = static_cast<std::uint8_t>(dot(bytes, x, y)); });
            g_kept[k].cells = true;
        } else if (!ours) {
            continue;
        }
        g_game = &g;
        const bool xbox = g_xbox;
        if (xbox) each(g, [&](int i, int at, int x, int y) { put(bytes, x, y, drawn(i, at)); });
        else if (ours && g_kept[k].cells) each(g, [&](int i, int at, int x, int y) { put(bytes, x, y, g_kept[k].dots[i][at]); });
        std::fprintf(stderr, "[icons] %s: the buttons of %s\n", g.name, xbox ? "an Xbox controller" : "the PS2 pad");
        return;
    }
}

void palette(std::uint32_t place, std::uint8_t *bytes) {
    if (!g_game) return;
    Kept &kept = g_kept[g_game - kGames];
    for (int i = 0; i < kIcons; ++i) {
        if (g_game->cells[i].palette != place) continue;
        const std::size_t size = sizeof kXbox[i].colours;
        const bool ours = !std::memcmp(bytes, kXbox[i].colours, size);
        if (!ours) std::memcpy(kept.palettes[i], bytes, size), kept.colours[i] = true;
        if (g_xbox) std::memcpy(bytes, kXbox[i].colours, size);
        else if (ours && kept.colours[i]) std::memcpy(bytes, kept.palettes[i], size);
        return;
    }
}

void change(const ps2::SentPicture &p, std::uint8_t *bytes) { p.place == kPicture ? picture(bytes) : palette(p.place, bytes); }

}

void start() {
    static ps2::SentPicture watched[1 + 0x3F3B - 0x3F25 + 1];
    int n = 0;
    watched[n++] = {kPicture, kWide / 64, 0x14, kWide, 256};
    for (std::uint32_t p = 0x3F25; p <= 0x3F3B; ++p) watched[n++] = {p, 1, 0, 8, 2};
    g_xbox = settings().xbox;
    ps2::watch_pictures(watched, n, change);
}

void every_frame() {
    const bool xbox = settings().xbox;
    if (g_xbox.exchange(xbox) != xbox) ps2::change_pictures_again();
}

}
