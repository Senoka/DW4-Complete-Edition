#pragma once

// Drawing on the game's 2D screens the way the game does it: packets for the graphics chip in our own memory, put into the drawing list of the
// picture that is being made. Coordinates are those of the menus, 640 x 448.

#include "dw4ce.hpp"
#include "ps2/memory.hpp"

#include <algorithm>
#include <cstdint>
#include <string>

namespace dw4ce::draw {

using namespace ps2;

constexpr std::uint32_t kBuffer = 0x70003FF0, kFieldLines = 0x70003FF4, kDrawList = 0x44DD80;
constexpr std::uint32_t kFontTex0 = 0x458F50, kFontWidths = 0x300600;  // of Xtreme Legends; Empires has them elsewhere
inline bool empires() { return dw4ce::running() == dw4ce::Game::Empires; }
inline std::uint32_t font_at() { return empires() ? 0x4BE210u : kFontTex0; }
inline std::uint32_t widths_at() { return empires() ? 0x374C60u : kFontWidths; }

struct Packet {
    std::uint32_t start, at;
    explicit Packet(std::uint32_t address) : start(address), at(address + 16) {}
    void two(std::uint64_t a, std::uint64_t b) { st64(at, a), st64(at + 8, b), at += 16; }
    std::uint32_t close() {  // its VIF code; returns the size in quadwords
        const std::uint32_t words = (at - start) / 16;
        st64(start, 0x13000000u);
        st64(start + 8, static_cast<std::uint64_t>(0x51000000u | (words - 1)) << 32);
        return words;
    }
};

inline std::uint32_t draw_list() { return (empires() ? 0x4B3800u : kDrawList) + (ld32(kBuffer) & 1) * 0x20; }

// The game's 0x102DC0: one more reference in the drawing list
inline void link(std::uint32_t address, std::uint32_t quads, std::uint32_t vif1 = 0) {
    const std::uint32_t list = draw_list(), to = ld32(list);
    if (ld32(list + 8) || (to & 15)) return;  // never at the places the hooks draw at
    st32(to, 0x30000000u | quads), st32(to + 4, address), st32(to + 8, 0), st32(to + 12, vif1);
    st32(list, to + 16);
}

// The game's 0x1330D0: sends a picture and its palette to video memory
inline void upload(std::uint32_t block) {
    if (const std::uint32_t data = ld32(block + 0x120)) link(block, 7), link(data, ld32(block + 0x124), 0x51000000u | ld32(block + 0x124));
    if (const std::uint32_t clut = ld32(block + 0x130)) link(block + 0x70, 7), link(clut, ld32(block + 0x134), 0x51000000u | ld32(block + 0x134));
    link(block + 0xE0, 3);
}

inline std::uint32_t screen_x(int x) { return static_cast<std::uint32_t>(x * 16 + 0x6C00); }
inline std::uint32_t screen_y(int y) { return static_cast<std::uint32_t>((y * 16 - 0xE00) / std::max<int>(static_cast<int>(ld32(kFieldLines)), 1) + 0x8000); }

struct Box {
    int x, y, w, h;
};
inline void sprite(Packet &p, std::uint64_t tex0, Box from, Box to, std::uint32_t alpha, int z = 2, bool smooth = false, std::uint32_t colour = 0x808080) {
    p.two(0x1000000000008003ull, 0xE);
    p.two(0x8000000044ull, 0x42);
    p.two(0x5000D, 0x47);
    p.two(smooth ? 0x60 : 0, 0x14);
    p.two(0x8400000000008001ull, 0x53531860);
    p.two(0x156, tex0);
    const auto field = [](int v, int at) { return static_cast<std::uint64_t>(v & 0x3FF) << at; };
    p.two(0xAu | field(from.x, 4) | field(from.x + from.w - 1, 14) | field(from.y, 24) | field(from.y + from.h - 1, 34), 0x3F80000000000000ull | alpha << 24 | colour);
    const auto uv = [](int u, int v) { return static_cast<std::uint64_t>(v * 16 + 8) << 16 | static_cast<std::uint64_t>(u * 16 + 8); };
    const auto xy = [z](int x, int y) { return static_cast<std::uint64_t>(z) << 32 | static_cast<std::uint64_t>(screen_y(y)) << 16 | screen_x(x); };
    p.two(uv(from.x, from.y), xy(to.x, to.y));
    p.two(uv(from.x + from.w, from.y + from.h), xy(to.x + to.w, to.y + to.h));
}

// A packet the game made, copied to `to` with everything in it so many lines lower. For packets that begin with a VIF code in a quadword of its own
// and hold no pictures, as all those of the menus do
inline void lowered(std::uint32_t from, std::uint32_t quads, std::uint32_t to, int lines) {
    const std::uint32_t by = screen_y(lines) - screen_y(0);
    for (std::uint32_t i = 0; i < quads * 16; i += 8) st64(to + i, ld64(from + i));
    const auto lower = [by](std::uint32_t y) { st16(y, static_cast<std::uint16_t>(ld16(y) + by)); };
    const std::uint32_t end = to + quads * 16;
    for (std::uint32_t at = to + 16; at + 16 <= end;) {
        const std::uint64_t tag = ld64(at), what = ld64(at + 8);
        const std::uint32_t loops = tag & 0x7FFF, kind = tag >> 58 & 3, regs = (tag >> 60) ? static_cast<std::uint32_t>(tag >> 60) : 16;
        at += 16;
        const std::uint32_t size = kind == 0 ? loops * regs * 16 : kind == 1 ? (loops * regs + 1) / 2 * 16 : loops * 16;
        if (at + size > end) return;
        for (std::uint32_t n = 0; kind < 2 && n < loops * regs; ++n) {
            const std::uint32_t reg = what >> (n % regs) * 4 & 15, value = at + n * (kind ? 8 : 16);
            const std::uint32_t written = kind == 0 && reg == 14 ? ld8(value + 8) : reg;
            if (written != 4 && written != 5 && written != 12 && written != 13) continue;
            lower(kind == 0 && reg != 14 ? value + 4 : value + 2);
        }
        at += size;
    }
}

// A plain field of one colour
inline void field(Packet &p, Box b, std::uint32_t colour, std::uint32_t alpha, int z = 2) {
    const auto xy = [z](int x, int y) { return static_cast<std::uint64_t>(z) << 32 | static_cast<std::uint64_t>(screen_y(y)) << 16 | screen_x(x); };
    p.two(0x1000000000008005ull, 0xE);
    p.two(0x8000000044ull, 0x42);
    p.two(0x46, 0x00);
    p.two(0x3F80000000000000ull | alpha << 24 | colour, 0x01);
    p.two(xy(b.x, b.y), 0x05);
    p.two(xy(b.x + b.w, b.y + b.h), 0x05);
}

inline int advance(char ch) { return static_cast<int>(ld32(widths_at() + (static_cast<unsigned char>(ch) - 0x20) * 4)) + 1; }

// A text in the game's own font, broken between words at `width`
inline void text(Packet &p, const std::string &s, int x0, int y, int width, std::uint32_t alpha, int z = 6, std::uint32_t colour = 0x808080) {
    const std::uint64_t font = ld64(font_at());
    int x = x0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\n') {
            x = x0, y += 20;
            continue;
        }
        if (i == 0 || s[i - 1] == ' ') {
            int word = 0;
            for (std::size_t k = i; k < s.size() && s[k] != ' ' && s[k] != '\n'; ++k) word += advance(s[k]);
            if (x > x0 && x + word > x0 + width) x = x0, y += 20;
        }
        const int n = static_cast<unsigned char>(s[i]) - 0x20;
        if (n < 0 || n > 95) continue;
        if (n) sprite(p, font, {n % 16 * 16, n / 16 * 20, 16, 20}, {x, y, 16, 20}, alpha, z, true, colour);
        x += advance(s[i]);
    }
}

// One line that has only so much room: when it is longer its letters stand closer and are as much narrower, so it never goes on in the next row or into the next column
inline void line(Packet &p, const std::string &s, int x0, int y, int room, std::uint32_t alpha, int z = 6, std::uint32_t colour = 0x808080) {
    int wide = 0;
    for (const char ch : s) wide += static_cast<unsigned char>(ch) >= 0x20 ? advance(ch) : 0;
    if (wide <= room) return text(p, s, x0, y, 1000, alpha, z, colour);
    const float by = static_cast<float>(room) / static_cast<float>(wide);
    const std::uint64_t font = ld64(font_at());
    float x = static_cast<float>(x0);
    for (const char ch : s) {
        const int n = static_cast<unsigned char>(ch) - 0x20;
        if (n < 0 || n > 95) continue;
        if (n) {
            sprite(p, font, {n % 16 * 16, n / 16 * 20, 16, 20}, {0, y, 16, 20}, alpha, z, true, colour);
            // its two corners, in sixteenths of a dot
            const auto across = [&](std::uint32_t back, float at) { st16(p.at - back, static_cast<std::uint16_t>(static_cast<int>(at * 16.0f) + 0x6C00)); };
            across(24, x), across(8, x + 16 * by);
        }
        x += static_cast<float>(advance(ch)) * by;
    }
}

}  // namespace dw4ce::draw
