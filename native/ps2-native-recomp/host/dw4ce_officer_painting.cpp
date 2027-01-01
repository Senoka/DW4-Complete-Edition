// The game has half-length paintings of its 42 characters and two silhouettes for one's own (archive 8, 55 sectors each). The number of a
// character's painting is also that of his small portrait, and the officers have portraits from 44 on but no painting: the page with the points after a
// battle was lost, because it sent whatever comes behind the archive to the graphics chip. Here such a painting is made from the portrait: three
// times as large, which is the size of the faces in the paintings, a little sharpened, and with soft edges.

#include "dw4ce.hpp"
#include "dw4ce_dw5.hpp"

#include "ps2/memory.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace dw4ce::officers {

using namespace ps2;

namespace {

constexpr std::uint32_t kPaintingArchive = 8, kPaintingSectors = 55, kFirstPortrait = 44, kPortraits = 61;
constexpr std::uint32_t kNameArchive = 10, kNameSectors = 3;
constexpr std::uint32_t kPortraitBlocks = 0x487BE0, kBlockSize = 0x140;  // what sends a portrait to video memory: its size, pixels and colours
constexpr int kWide = 64, kHigh = 80, kTimes = 3, kBigWide = kWide * kTimes, kBigHigh = kHigh * kTimes;
constexpr int kPaintingWide = 288, kPaintingHigh = 384, kLeft = (kPaintingWide - kBigWide) / 2, kTop = 70;
constexpr std::uint32_t kPixels = 0x40, kColours = kPixels + kPaintingWide * kPaintingHigh;  // in the file, a TIM2 with 256 colours
constexpr float kSharp = 0.8f;

std::uint32_t g_wanted = 0, g_archive = 0, g_stack = 0, g_face = 0;  // between the two hooks, which are one call of the game's; it waits for the disc in between

using Pixel = std::array<float, 4>;  // red, green and blue times alpha, and alpha (0 to 128)
using Colour = std::array<std::uint8_t, 4>;

int unswizzled(int i) { return (i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1; }  // the order of the colours in video memory

float cubic(float x) {
    x = std::fabs(x);
    return x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-0.5f * x + 2.5f) * x - 4) * x + 2 : 0.0f;
}

// `from` with its lines `times` as long, and turned over: each column of it is a line of the result. Done twice it is the whole picture enlarged
std::vector<Pixel> longer(const std::vector<Pixel> &from, int wide, int high, int times) {
    std::vector<Pixel> to(from.size() * static_cast<std::size_t>(times));
    for (int x = 0; x < wide * times; ++x) {
        const float at = (static_cast<float>(x) + 0.5f) / static_cast<float>(times) - 0.5f;
        const int first = static_cast<int>(std::floor(at)) - 1;
        for (int k = 0; k < 4; ++k) {
            const float share = cubic(at - static_cast<float>(first + k));
            const int source = std::clamp(first + k, 0, wide - 1);
            for (int y = 0; y < high; ++y)
                for (std::size_t i = 0; i < 4; ++i) to[static_cast<std::size_t>(x * high + y)][i] += share * from[static_cast<std::size_t>(y * wide + source)][i];
        }
    }
    return to;
}

std::vector<Pixel> blurred(const std::vector<Pixel> &from, int wide, int high) {
    std::vector<Pixel> to(from.size());
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x)
            for (int v = -2; v <= 2; ++v)
                for (int u = -2; u <= 2; ++u) {
                    const float share = static_cast<float>((3 - std::abs(u)) * (3 - std::abs(v))) / 81.0f;
                    const Pixel &p = from[static_cast<std::size_t>(std::clamp(y + v, 0, high - 1) * wide + std::clamp(x + u, 0, wide - 1))];
                    for (std::size_t i = 0; i < 4; ++i) to[static_cast<std::size_t>(y * wide + x)][i] += share * p[i];
                }
    return to;
}

// 255 colours for the picture and the number of each of its pixels, 0 for nothing. The box of colours that is furthest off for the most pixels is cut in
// the middle of them until there are enough; then every pixel takes the nearest and hands what is missing on to its neighbours
std::vector<Colour> colours_of(const std::vector<Colour> &picture, int wide, std::vector<std::uint8_t> &numbers) {
    struct Box { std::size_t from, to, side; float off; };
    std::vector<std::uint32_t> order;
    for (std::uint32_t i = 0; i < picture.size(); ++i)
        if (picture[i][3]) order.push_back(i);
    const auto measured = [&](std::size_t from, std::size_t to) {
        Colour low{255, 255, 255, 255}, high{};
        for (std::size_t k = from; k < to; ++k)
            for (std::size_t i = 0; i < 4; ++i) low[i] = std::min(low[i], picture[order[k]][i]), high[i] = std::max(high[i], picture[order[k]][i]);
        Box box{from, to, 0, 0};
        for (std::size_t i = 0; i < 4; ++i) {
            const auto length = static_cast<float>(std::max(0, high[i] - low[i]));
            if (const float off = length * length * static_cast<float>(to - from) * (i == 3 ? 0.25f : 1.0f); off > box.off) box.side = i, box.off = off;
        }
        return box;
    };
    numbers.assign(picture.size(), 0);
    if (order.empty()) return {};
    std::vector<Box> boxes{measured(0, order.size())};
    while (boxes.size() < 255) {
        const auto widest = std::max_element(boxes.begin(), boxes.end(), [](const Box &a, const Box &b) { return a.off < b.off; });
        if (widest->off <= 0) break;
        const Box box = *widest;
        const std::size_t middle = (box.from + box.to) / 2;
        const auto at = [&](std::size_t k) { return order.begin() + static_cast<std::ptrdiff_t>(k); };
        std::nth_element(at(box.from), at(middle), at(box.to), [&](std::uint32_t a, std::uint32_t b) { return picture[a][box.side] < picture[b][box.side]; });
        *widest = measured(box.from, middle);
        boxes.push_back(measured(middle, box.to));
    }
    std::vector<Colour> colours;
    for (const Box &box : boxes) {
        std::array<std::uint32_t, 4> sum{};
        const auto count = static_cast<std::uint32_t>(box.to - box.from);
        if (!count) continue;
        for (std::size_t k = box.from; k < box.to; ++k)
            for (std::size_t i = 0; i < 4; ++i) sum[i] += picture[order[k]][i];
        Colour colour;
        for (std::size_t i = 0; i < 4; ++i) colour[i] = static_cast<std::uint8_t>(sum[i] / count);
        colours.push_back(colour);
    }
    std::sort(order.begin(), order.end());
    std::vector<std::array<float, 4>> missing(picture.size() + static_cast<std::size_t>(wide) + 1);
    for (const std::uint32_t i : order) {
        std::array<float, 4> want;
        for (std::size_t k = 0; k < 4; ++k) want[k] = static_cast<float>(picture[i][k]) + missing[i][k];
        std::size_t best = 0;
        float least = 1e30f;
        for (std::size_t n = 0; n < colours.size(); ++n) {
            float far = 0;
            for (std::size_t k = 0; k < 4; ++k) far += (want[k] - static_cast<float>(colours[n][k])) * (want[k] - static_cast<float>(colours[n][k]));
            if (far < least) least = far, best = n;
        }
        numbers[i] = static_cast<std::uint8_t>(best + 1);
        for (std::size_t k = 0; k < 4; ++k) {
            const float off = std::clamp(want[k] - static_cast<float>(colours[best][k]), -12.0f, 12.0f) / 16;
            const auto line = static_cast<std::size_t>(wide);
            missing[i + 1][k] += off * 7, missing[i + line - 1][k] += off * 3, missing[i + line][k] += off * 5, missing[i + line + 1][k] += off;
        }
    }
    return colours;
}

// The portrait `times` as large as it is; empty if there is none
std::vector<Pixel> portrait_at(std::uint32_t portrait, int times) {
    const std::uint32_t own = looks::face_block(portrait), block = own ? own : kPortraitBlocks + portrait * kBlockSize, pixels = ld32(block + 0x120), palette = ld32(block + 0x130);
    if ((!own && portrait >= kPortraits) || ld32(block + 0x40) != kWide || ld32(block + 0x44) != kHigh || !pixels || !palette) return {};
    std::vector<Pixel> small(kWide * kHigh);
    for (std::uint32_t i = 0; i < small.size(); ++i) {
        const std::uint32_t colour = ld32(palette + static_cast<std::uint32_t>(unswizzled(ld8(pixels + i))) * 4);
        const float alpha = static_cast<float>(std::min<std::uint32_t>(colour >> 24, 128));
        small[i] = {static_cast<float>(colour & 255) * alpha, static_cast<float>(colour >> 8 & 255) * alpha, static_cast<float>(colour >> 16 & 255) * alpha, alpha};
    }
    return longer(longer(small, kWide, kHigh, times), kHigh, kWide * times, times);
}

// The same a little sharpened and with soft edges; empty if there is none
std::vector<Colour> large(std::uint32_t portrait, int times) {
    const int wide = kWide * times, high = kHigh * times;
    const std::vector<Pixel> big = portrait_at(portrait, times);
    if (big.empty()) return {};
    const std::vector<Pixel> soft = blurred(big, wide, high);

    std::vector<Colour> picture(big.size());
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x) {
            const auto i = static_cast<std::size_t>(y * wide + x);
            const float alpha = std::clamp(big[i][3], 0.0f, 128.0f), edge = std::min({1.0f, static_cast<float>(x + 1) / 14.0f, static_cast<float>(wide - x) / 14.0f, static_cast<float>(high - y) / 40.0f});
            if (alpha < 1 || soft[i][3] < 1) continue;
            for (std::size_t k = 0; k < 3; ++k) {
                const float sharp = big[i][k] / alpha, smooth = soft[i][k] / soft[i][3];
                picture[i][k] = static_cast<std::uint8_t>(std::clamp(sharp + (sharp - smooth) * kSharp, 0.0f, 255.0f));
            }
            picture[i][3] = static_cast<std::uint8_t>(alpha * edge);
        }
    return picture;
}

void paint(std::uint32_t portrait, std::uint32_t file) {
    for (std::uint32_t i = 0; i < kPaintingWide * kPaintingHigh + 0x400; i += 4) st32(file + kPixels + i, 0);
    const std::vector<Colour> picture = large(portrait, kTimes);
    if (picture.empty()) return;
    std::vector<std::uint8_t> numbers;
    const std::vector<Colour> colours = colours_of(picture, kBigWide, numbers);
    for (std::size_t i = 0; i < colours.size(); ++i)
        for (std::uint32_t k = 0; k < 4; ++k) st8(file + kColours + static_cast<std::uint32_t>(unswizzled(static_cast<int>(i) + 1)) * 4 + k, colours[i][k]);
    for (int y = 0; y < kBigHigh; ++y)
        for (int x = 0; x < kBigWide; ++x)
            st8(file + kPixels + static_cast<std::uint32_t>((kTop + y) * kPaintingWide + kLeft + x), numbers[static_cast<std::size_t>(y * kBigWide + x)]);
}

// How far down the eyes are, in the portrait twice as large, from portrait 44 on
constexpr int kEyes[kPortraits - kFirstPortrait] = {75, 73, 73, 72, 73, 78, 77, 71, 69, 75, 78, 72, 70, 84, 77, 74, 96};
constexpr int kOwnEyes[8] = {67, 63, 66, 67, 66, 71, 63, 61};  // and in those of dw4ce_looks.cpp, by the figure, 54 of each

}  // namespace

// The rankings have a strip of each character's face, 128 x 24, with the eyes; all of them share one palette (at `palette` in the file, in the order
// of video memory). They look to the left there, and the portraits to the right
// The same portrait three times as large (192 x 240 dots, alpha up to 128), for the select screen. Null if there is none
const std::vector<std::array<std::uint8_t, 4>> *large_face(std::uint32_t portrait) {
    static std::uint32_t whose = 0;
    static std::vector<Colour> picture;
    if (whose != portrait) picture = large(portrait, 3), whose = portrait;
    return picture.empty() ? nullptr : &picture;
}

void draw_eyes(std::uint32_t portrait, std::uint32_t strip, std::uint32_t palette) {
    const std::vector<Pixel> big = portrait < kFirstPortrait ? std::vector<Pixel>{} : portrait_at(portrait, 2);
    const int eyes = portrait < kPortraits ? kEyes[portrait < kFirstPortrait ? 0 : portrait - kFirstPortrait] : dw5::eyes(portrait) ? static_cast<int>(dw5::eyes(portrait)) : portrait < 0x100 ? 74 : kOwnEyes[(portrait - 0x100) / 54 % 8];
    std::array<Pixel, 256> colours;
    for (int k = 0; k < 256; ++k)
        for (std::uint32_t i = 0; i < 4; ++i) colours[static_cast<std::size_t>(k)][i] = ld8(palette + static_cast<std::uint32_t>(unswizzled(k)) * 4 + i);
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < kWide * 2; ++x) {
            Pixel want{};
            if (!big.empty()) {
                const Pixel &p = big[static_cast<std::size_t>((eyes - 13 + y) * kWide * 2 + kWide * 2 - 1 - x)];
                want[3] = std::clamp(p[3], 0.0f, 128.0f);
                for (std::size_t i = 0; i < 3 && want[3] >= 1; ++i) want[i] = std::clamp(p[i] / want[3], 0.0f, 255.0f);
            }
            std::size_t best = 0;
            float least = 1e30f;
            for (std::size_t k = 0; k < colours.size(); ++k) {
                const Pixel &have = colours[k];
                float far = 0;
                for (std::size_t i = 0; i < 3; ++i) far += (want[i] - have[i]) * (want[i] - have[i]);
                far = far * std::max(want[3], have[3]) / 128 + 4 * (want[3] - have[3]) * (want[3] - have[3]);
                if (far < least) least = far, best = k;
            }
            st8(strip + static_cast<std::uint32_t>(y * kWide * 2 + x), static_cast<std::uint8_t>(best));
        }
}

// The game loads a part of an archive: a0 the archive, a1 the first sector, a2 how many. Instead of a painting there is none of, the first one is
// loaded, for its size and form, and the same with a name of the versus screen,
std::uint32_t painting_wanted(Cpu &c) {  // 0x130930
    if (dw2::sky(c)) return 0;
    if (dw5::weapons_shown(c)) return 0;
    const std::uint32_t archive = c.r[4].w[0], size = c.r[6].w[0], number = size ? c.r[5].w[0] / size : 0;
    // on the versus screen both are asked for one after the other and nobody is in a battle yet: s2 has his number there
    const bool painting = archive == kPaintingArchive && size == kPaintingSectors && (number < kPortraits || dw5::face(number)), versus = c.r[31].w[0] == 0x635284;
    const std::uint32_t face = !painting ? 0 : versus ? looks::face_of_number(ld32(c.r[18].w[0] + 0x1794)) : dw5::face(number) ? dw5::face(number) : number >= 42 ? looks::face_of_player(number) : 0;
    if (!((painting && (number >= kFirstPortrait || face)) || (archive == kNameArchive && size == kNameSectors && (officer(number) || made(number)))) || c.r[5].w[0] % size) return 0;
    g_face = face, g_wanted = number, g_archive = archive, g_stack = c.r[29].w[0];
    c.r[5].sd[0] = 0;
    return 0;
}

// and the portrait takes its place. s1 is where it was loaded to
std::uint32_t painting_loaded(Cpu &c) {  // 0x130A38
    if (!g_wanted || c.r[29].w[0] + 0x40 != g_stack) return 0;
    const std::uint32_t own = g_face;
    if (g_archive == kPaintingArchive) own && looks::painted(own, c.r[17].w[0]) ? void() : paint(own ? own : g_wanted, c.r[17].w[0]);
    else draw_versus_name(g_wanted, c.r[17].w[0] + kPixels);
    g_wanted = 0;
    return 0;
}

}  // namespace dw4ce::officers
