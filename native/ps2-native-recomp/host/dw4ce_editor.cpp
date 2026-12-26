// Everything of Empires' officer editor in Xtreme Legends' own.
//
// OFFICER EDIT of Xtreme Legends (overlay OVL_EDT.BIN) goes through SELECT FILE, ENTER NAME, SELECT GENDER, CREATE MODEL, SELECT MOTION and CONFIRM. In
// place of SELECT GENDER comes one page with all of it, and CREATE MODEL, SELECT MOTION and CHANGE are left out: the six figures, the man and the woman the
// game had itself, six colours, four
// parts, six voices, the moves of all 42 characters and of Fu Xi and Nu Wa, the types and the skills of Empires. The background, the title, the 3D figure, turning it, the
// question before it is saved and the saving are the game's. An officer who is there already opens that page too; the game itself could only delete him.
//
// The editor has its two figures, and the moves and weapons of some characters, in memory from the beginning. Another figure, other moves or another
// weapon are loaded when they are chosen, by the game's own routines, while whatever they ask for is read at once (reads_now): nothing waits for a disc.
// Of the moves one place behind the game's own list is ours, and its files change; weapons stay until the editor is left, which frees all of it.
//
// Everything the page knows is in the game's memory, so it is part of a saved state. In dw4ce_edited.cpp is what becomes of an officer when he is saved.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::editor {

using namespace ps2;
using namespace draw;

namespace {

#define ENTER_EDT(address) address##u
constexpr std::uint32_t kReturn = 1u, kGp = 0x36A2F0;
void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }

// the game's
constexpr std::uint32_t kPressed = kGp - 0x75D8, kHeld = kGp - 0x75DC, kRepeated = kGp - 0x75D4;
constexpr std::uint32_t kFilePage = kGp - 0x7138, kGenderPage = kGp - 0x7140, kNamePage = kGp - 0x712C, kConfirmPage = kGp - 0x7128;  // pointers
constexpr std::uint32_t kPeopleShown = kGp - 0x7F30, kShapes = 0x5D5B90, kPersonSize = 0x230, kFirstPerson = 5;
constexpr std::uint32_t kPartsLoaded = kGp - 0x7410, kSwing = kGp - 0x77F8, kWeaponRows = kGp - 0x7838, kWeapons = 0x54F2A0;
constexpr std::uint32_t kShapeData = 0x7619DC0;  // where mods/limits.txt has moved it to
constexpr std::uint32_t kBodyList = kinds::kBodies, kBodies = kinds::kNear, kBodiesFar = kinds::kFar, kModels = 0x31B8C0, kTextures = 0x31B8F0;
constexpr std::uint32_t kStyleList = kinds::kMoves, kStyles = kinds::kMoveTable, kStyle = 32, kGroups = kinds::kShared, kGroups2 = kinds::kShared2, kNoStyle = 0x44, kNoBody = 0x47;
constexpr std::uint32_t kStyleRows = 0x31CE50, kNames = 0x3345B0, kSlots = 0x464578, kSlot = 64, kFiles = 0x453320;
constexpr std::uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kTriangle = 0x1000, kCross = 0x4000, kSquare = 0x8000;
// pages of the editor
constexpr std::uint32_t kSelectFile = 2, kEnterName = 3, kOurs = 4, kConfirm = 7, kChange = 8;

// ours
constexpr std::uint32_t kPage = 0x50F4000, kBlock = kPage + 0x100, kTitle = kPage + 0x280, kPicture = 0x50F5000, kPackets = 0x5100000, kPacketSize = 0x8000;
constexpr std::uint32_t kReady = kPage, kRow = kPage + 4, kShown = kPage + 0x30, kLoadedStyle = kPage + 0x38, kPlace = kPage + 0x3C, kKept = kPage + 0x40, kOld = kPage + 0x84,
                        kPartBytes = kPage + 0x90, kWaiting = kPage + 0xA0, kAsked = kPage + 0xA4, kReadyMark = 0x34454449;
enum Value : std::uint32_t { kFigure, kVoice, kType, kSkill, kColour, kPart, kMoves = kPart + 4, kValues };
constexpr std::uint32_t value_at(std::uint32_t v) { return kPage + 8 + v * 4; }
std::uint32_t value(std::uint32_t v) { return ld32(value_at(v)); }
void put(std::uint32_t v, std::uint32_t to) { st32(value_at(v), to); }

enum Row : std::uint32_t { row_name, row_model, row_colour, row_head, row_chest, row_limbs, row_hip, row_voice, row_motion, row_type, row_skill, row_finished, kRows };

const char *const kFigures[] = {"Hero", "Warrior", "Strategist", "Princess", "Amazon", "Girl", "Male", "Female"};
constexpr std::uint32_t kFigureCount = 8;
std::uint32_t body_of(std::uint32_t figure) { return figure < 6 ? figure >= 3 : figure - 6; }
std::uint32_t voice_with(std::uint32_t figure) { return figure < 6 ? figure : figure == 6 ? 0 : 3; }
// the six of Empires' editor, and the six of all the officers without a face of their own (44 to 49)
const char *const kVoices[] = {"Fiery", "Savage", "Calm", "Active", "Mild", "Innocent", "Officer 1", "Officer 2", "Officer 3", "Officer 4", "Officer 5", "Officer 6"};
constexpr std::uint32_t kVoiceCount = 12;
const char *const kTypes[] = {"Normal", "Berserker", "Defender", "Advisor", "Warrior", "Crusader", "Average"};
const char *const kSkills[] = {"Charge", "Shield", "Taunt", "Ambush", "Negotiate", "Support", "Rally", "Encourage", "Hawkeye"};
const char *const kColours[] = {"Blue", "Red", "Green", "Purple", "White", "Yellow"};
// The characters in the order of Empires' list: Wei, Wu, Shu, the others
// Whose moves can be chosen: the 42 characters as they stand in the character select, and two only edited officers have, the weapons of
// Fu Xi and Nu Wa. Both games' editors call them Great Sword and Rapier
constexpr std::uint32_t kFuXi = 42, kNuWa = 43, kMovesets = 44;
constexpr std::uint8_t kOrder[kMovesets] = {3,  4,  5,  11, 21, 22, 23, 28, 29, 30, 39, 6,  7,  8,  13, 15, 16, 24, 25, 31, 32,
                                     37, 38, 40, 0,  1,  2,  10, 14, 19, 20, 26, 33, 34, 41, 9,  12, 17, 18, 27, 35, 36, kFuXi, kNuWa};

bool g_now = false;

// A chosen voice says something: "I am a True Warrior of the Three Kingdoms!" (the man's and the woman's line on the disc, and the same of the four in
// tones.bin), and so do the officers in the original. The game has a channel for speech in battles only, so it is played from here, as loud as the effects
// are set.
constexpr std::uint32_t kLoudness = 0x463F8E;  // 0 to 15
constexpr std::uint16_t kSamples[kVoiceCount] = {8543, 9211, 9275, 8562, 9339, 9403, 8581, 8600, 8619, 8638, 8657, 8676};
std::uint32_t g_sample = 0, g_sample_age = 0;

bool here_now() { return ld32(0x61E540) == 0x27BDFFD0u && ld32(0x6226C0) == 0x27BDFCE0u; }  // the overlay of the editor is loaded
bool ours_now() { return on() && here_now(); }

std::uint32_t person(std::uint32_t body) { return ld32(kPeopleShown) + (kFirstPerson + body) * kPersonSize; }
std::uint32_t body_shown() { return ld32(ld32(kGenderPage) + 0x284) & 1; }

std::uint32_t guest(const Cpu &c, std::uint32_t function, std::initializer_list<std::uint32_t> args) {
    Guest g(c);
    int i = 0;
    for (const std::uint32_t a : args) g.arg(i++, a);
    return g.call(function);
}
std::uint64_t call64(const Cpu &c, std::uint32_t function, std::initializer_list<std::uint32_t> args) {
    Guest g(c);
    int i = 0;
    for (const std::uint32_t a : args) g.arg(i++, a);
    g.call(function);
    return g.w.r[2].d[0];
}

// ---------------------------------------------------------------- loading at once

void free_model(const Cpu &c, std::uint32_t at) {
    guest(c, 0x1CB520, {at});
    st32(at + 0x78, 0);
}

// The figure of Empires on one of the two people the editor shows. True when it is there. While the picture before is still being read (the channel of the vector unit runs) nothing it is made of
// may go: then he stays as he is, and show_waiting asks again. Changed at once, the vector unit got pieces of the new model as commands.
bool load_figure(const Cpu &c, std::uint32_t body, std::uint32_t figure) {
    if (ld32(kShown + body * 4) == figure + 1) return true;
    std::uint32_t i = 0;
    while (i < kinds::kMostBodies && ld8(kBodyList + i) != 42 + body && ld8(kBodyList + i) != kNoBody) ++i;
    const std::uint32_t parts = ld32(kPartsLoaded);
    if (ld8(kBodyList + i) != 42 + body || !parts) return true;
    const std::uint32_t now = static_cast<std::uint32_t>(frame_count());
    if (!ld32(kAsked)) st32(kAsked, now);
    if (ld32(0x10009000) & 0x100 && now - ld32(kAsked) < 10) return false;
    st32(kAsked, 0);
    // he goes, with everything he is made of
    const std::uint32_t shape = kShapes + (kFirstPerson + body) * 48;
    if (const std::uint32_t was = ld32(shape)) st8(was + 0x39A, 0), st32(shape, 0);
    // Also the record he is drawn with: 0x1CE860 keeps one that is his, with the bones of the figure before. Those of a woman have three things that
    // hang where the Warrior has four, elsewhere: his flaps stood up like spikes.
    if (const std::uint32_t record = kShapeData + ld8(person(body) + 0x196) * 64 + 0x28; ld32(record) == kFirstPerson + body) st32(record, 255);
    st8(person(body) + 0x193, 0);
    const std::uint32_t near = kBodies + i * 0x80, far = kBodiesFar + i * 0x80, first = parts + body * 0x600;
    free_model(c, near), free_model(c, far);
    for (std::uint32_t k = 0; k < 12; ++k) free_model(c, first + k * 0x80);
    figures::show(body, static_cast<int>(figure));
    // the other one's files, as 0x238230 and 0x20F710 order them
    g_now = true;
    guest(c, 0x1CB2F0, {near, far, 42 + body, 0, 0});
    for (std::uint32_t k = 0; k < 12; ++k) {
        const std::uint32_t at = first + k * 0x80;
        st32(at + 0x10, guest(c, 0x130140, {ld16(kTextures + body * 24 + k * 2)}));
        st32(at + 8, guest(c, 0x130140, {ld16(kModels + body * 24 + k * 2)}));
        st32(at + 0xC, 0), st32(at + 0x78, 0);
    }
    g_now = false;
    // and made ready, as 0x238050 and 0x20F630 do
    st32(near + 0x74, ld32(kSwing) + (42 + body) * 3 * 144);
    if (ld32(near + 0x10)) st64(near, call64(c, 0x1CB9E0, {near + 0x10, 0x3CC0, 0x2F00}));
    if (ld32(near + 8)) guest(c, 0x1CAF40, {near});
    st32(near + 0x7C, 0);
    for (std::uint32_t part = 0; part < 4; ++part) {
        const std::uint32_t place = figures::place_of(first, 3 * 0x80, part);
        for (std::uint32_t k = 0; k < 3; ++k) {
            const std::uint32_t at = first + (part * 3 + k) * 0x80;
            st64(at, call64(c, 0x1CB9E0, {at + 0x10, 0x3CC4 + part * 4, place}));
            guest(c, 0x1CAF40, {at});
        }
    }
    st32(kShown + body * 4, figure + 1);
    return true;
}

// The moves of a character: in the game's list already, or in our place behind it
void load_style(const Cpu &c, std::uint32_t style) {
    const std::uint32_t place = ld32(kPlace);
    std::uint32_t n = 0;
    for (; n < kinds::kMostMoves && ld8(kStyleList + n) != kNoStyle; ++n)
        if (ld8(kStyleList + n) == style && n + 1 != place) return;
    if (place && ld32(kLoadedStyle) == style + 1) return;
    if (!place && n >= kinds::kMostMoves - 1) return;
    const std::uint32_t at = place ? place - 1 : n, record = kStyles + at * kStyle;
    if (place) guest(c, 0x1CAA40, {record});
    for (std::uint32_t i = 0; i < 32; ++i)  // the lists of what is loaded for several of them
        if (place) st8(kGroups + i, ld8(kKept + i)), st8(kGroups2 + i, ld8(kKept + 32 + i));
        else st8(kKept + i, ld8(kGroups + i)), st8(kKept + 32 + i, ld8(kGroups2 + i));
    for (std::uint32_t i = 0; i < kStyle; i += 4) st32(record + i, 0);
    st8(kStyleList + at, static_cast<std::uint8_t>(style)), st8(kStyleList + at + 1, kNoStyle);
    g_now = true;
    guest(c, 0x1CA5D0, {record, style, 1});
    g_now = false;
    st16(record + 0x1C, 0x100), st32(record + 0x14, 0);
    guest(c, 0x1CA090, {record});
    st32(kPlace, at + 1), st32(kLoadedStyle, style + 1);
}

// The weapon in his hands, as 0x237390 gives it
void take_weapon(const Cpu &c, std::uint32_t body, std::uint32_t style) {
    const std::uint32_t kind = ld8(kStyleRows + style * 20), row = kind == 0x31 ? 0x21B : kind * 11 + 6;
    for (std::uint32_t k = 2; k-- > 0;) {
        const std::uint32_t id = ld8(ld32(kWeaponRows) + row * 16 + k), at = kWeapons + id * 0x80;
        if (id >= 0xFF || ld32(at + 8)) continue;
        g_now = true;
        guest(c, 0x1C9670, {id});
        g_now = false;
        if (ld32(at + 8)) guest(c, 0x1CAF40, {at});
    }
    guest(c, 0x1C8990, {kFirstPerson + body, row});
    guest(c, 0x1CEF50, {row, ld32(kShapeData + ld8(person(body) + 0x196) * 64 + 0x34)});
}

void show_person(const Cpu &c, std::uint32_t body) {
    const std::uint32_t style = value(kMoves);
    st32(kWaiting, 0);
    if (!load_figure(c, body, value(kFigure))) return st32(kWaiting, body + 1);
    load_style(c, style);
    for (std::uint32_t i = 0; i < 4; ++i) st8(kPartBytes + i, static_cast<std::uint8_t>(value(kPart + i)));
    guest(c, 0x2376F0, {body, value(kColour), 3, kPartBytes});
    take_weapon(c, body, style);
    for (std::uint32_t b = 0; b < 2; ++b)  // the other one may still have had the moves that are gone
        if (ld8(person(b) + 0x193)) guest(c, 0x237530, {b, style});
}

// Every picture of the editor: somebody whose figure is being changed
void show_waiting(const Cpu &c) {
    if (const std::uint32_t body = ld32(kWaiting); body == 1 || body == 2) show_person(c, body - 1);
}

// ---------------------------------------------------------------- the values

void begin_new() {
    for (std::uint32_t v = 0; v < kValues; ++v) put(v, 0);
    put(kMoves, kOrder[0]);
    st32(kRow, row_model), st32(kOld, 0);
}

void take_from(std::uint32_t slot) {
    const std::uint32_t at = kSlots + slot * kSlot;
    const auto marked = [at](std::uint32_t k, std::uint32_t otherwise) { return ld8(at + k) & 0x80 ? ld8(at + k) & 0x7Fu : otherwise; };
    const std::uint32_t figure = std::min(marked(0x3D, ld8(at + 0x1C) == 0x2B ? 7 : 6), kFigureCount - 1), rest = marked(0x3F, 0);
    put(kFigure, figure), put(kVoice, std::min(marked(0x3E, voice_with(figure)), kVoiceCount - 1)), put(kType, std::min(rest & 7, 6u)), put(kSkill, std::min(rest >> 3, 8u));
    put(kColour, std::min<std::uint32_t>(ld8(at + 0x1D), 5));
    for (std::uint32_t i = 0; i < 4; ++i) put(kPart + i, std::min<std::uint32_t>(ld8(at + 0x30 + i), 2));
    put(kMoves, ld8(at + 0x1E));
    st32(kOld, 1);
}

std::string name_of(std::uint32_t style) {
    if (style == kFuXi) return "Great Sword";
    if (style == kNuWa) return "Rapier";
    if (style >= kMovesets) return "Original";  // one of the plain ones the old editor had
    std::string s;
    for (std::uint32_t p = ld32(kNames + style * 4), i = 0; i < 20 && ld8(p + i); ++i) s += static_cast<char>(ld8(p + i));
    return s;
}

std::string shown_value(std::uint32_t row) {
    switch (row) {
    case row_name: {
        std::string s;
        for (std::uint32_t p = ld32(kNamePage) + 0x2EE0, i = 0; i < 8 && ld8(p + i); ++i) s += static_cast<char>(ld8(p + i));
        return s;
    }
    case row_model: return kFigures[std::min(value(kFigure), kFigureCount - 1)];
    case row_colour: return kColours[std::min(value(kColour), 5u)];
    case row_head: case row_chest: case row_limbs: case row_hip: return "Style " + std::to_string(value(kPart + row - row_head) + 1);
    case row_voice: return kVoices[std::min(value(kVoice), kVoiceCount - 1)];
    case row_motion: return name_of(value(kMoves));
    case row_type: return kTypes[std::min(value(kType), 6u)];
    case row_skill: return kSkills[std::min(value(kSkill), 8u)];
    default: return "";
    }
}

void sound(const Cpu &c, std::uint32_t which) { guest(c, 0x19A800, {which}); }

void go_to(const Cpu &c, std::uint32_t page) {
    guest(c, 0x62B940, {0x10, 0x10, 0});
    guest(c, 0x62B820, {page, 0});
}

void help(const Cpu &c) { guest(c, 0x1B0660, {ld32(kRow) == row_name || ld32(kRow) == row_finished ? 0x34u : 0x33u, 0xFFC8, 1}); }

// ---------------------------------------------------------------- the picture

void labels_ready(const Cpu &c) {
    if (ld32(kReady) == kReadyMark) return;
    static const std::vector<std::uint8_t> picture = [] {
        std::vector<std::uint8_t> data;
        if (std::FILE *f = os::open(g_options.game_dir + "/editor.bin", "rb")) {
            std::uint8_t part[4096];
            for (std::size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) data.insert(data.end(), part, part + n);
            std::fclose(f);
        }
        return data;
    }();
    for (std::uint32_t i = 0; i < picture.size() && i < 0xB000; ++i) st8(kPicture + i, picture[i]);
    for (std::uint32_t i = 0; i < 0x140; i += 4) st32(kBlock + i, 0), st32(kTitle + i, 0);
    guest(c, 0x133240, {kBlock, kPicture + ld32(kPicture + 8), 0x2600, 0x3D64});
    guest(c, 0x133240, {kTitle, kPicture + ld32(kPicture + 12), 0x2660, 0x3D68});
    st32(kReady, kReadyMark);
}

int width(const std::string &s) {
    int w = 0;
    for (const char ch : s) w += advance(ch);
    return w;
}

constexpr int kFront = static_cast<int>(kFrontDepth);

// A small triangle beside a value that can be changed, pointing left (-1) or right (1)
void arrow(Packet &p, int x, int y, int way, std::uint32_t alpha) {
    for (int i = 0; i < 5; ++i) field(p, {x + way * i * 2, y - (4 - i), 2, 2 * (4 - i) + 1}, 0x20C8E8, alpha, kFront);
}

constexpr int kBar = 86;
void bar(Packet &p, const char *name, int x, int y, std::uint32_t amount, std::uint32_t most, std::uint32_t colour, std::uint32_t alpha) {
    text(p, name, x, y - 9, 200, alpha, kFront, 0x707070);
    field(p, {x + kBar, y, 56, 5}, 0x202020, alpha * 3 / 4, kFront - 1);
    field(p, {x + kBar, y, static_cast<int>(std::min(amount, most) * 56 / most), 5}, colour, alpha, kFront);
}

void draw_page(const Cpu &c, std::uint32_t title, std::uint32_t alpha, bool choosing) {
    labels_ready(c);
    guest(c, 0x61D290, {0xD, 0x80});
    if (!choosing) guest(c, 0x61BDA0, {title + (ld32(kBuffer) & 1) * 0xA0, 0, alpha});
    for (std::uint32_t body = 0; body < 2; ++body) guest(c, 0x62CD00, {body});
    guest(c, 0x61CD00, {0x17, 0}), guest(c, 0x61CCF0, {0x17});  // the light behind the game's own rows
    upload(kBlock);
    if (choosing) upload(kTitle);
    Packet p(kPackets + (ld32(kBuffer) & 1) * kPacketSize);
    const std::uint64_t letters = ld64(kBlock + 0x110);
    const std::uint32_t chosen = choosing ? ld32(kRow) : kRows;
    constexpr int kLeftEdge = 26, kMiddle = 218, kTop = 58, kStep = 24, kGap = 8;
    if (choosing) sprite(p, ld64(kTitle + 0x110), {0, 0, 256, 48}, {0, 16, 256, 48}, alpha, kFront - 2);
    for (int i = 0; i < 8; ++i) field(p, {0, kTop - 2, 292 + i * 5, 11 * kStep + 4}, 0, alpha / 14, kFront - 4);  // a shade, so that one can read on the fire
    for (std::uint32_t row = 0; row < kRows; ++row) {
        if (row == row_finished && !choosing) continue;
        const int y = kTop + static_cast<int>(row) * kStep + (row == row_finished ? kGap : 0);
        const bool bright = row == chosen;
        if (bright)
            for (int i = 0; i < 6; ++i)
                field(p, row == row_finished ? Box{kLeftEdge - 6 + i * 4, y + 4 + i, 140 - i * 8, 20 - i * 2} : Box{kMiddle - 84 + i * 6, y + 4 + i, 168 - i * 12, 20 - i * 2}, 0xC05818, alpha / 5, kFront - 3);
        field(p, {kLeftEdge, y + 25, row == row_finished ? 128 : 276, 1}, 0x808080, alpha / 3, kFront - 3);
        sprite(p, letters, {0, static_cast<int>(row) * 32, 128, 28}, {kLeftEdge, y, 128, 28}, alpha, kFront - 1, false, bright || !choosing ? 0x808080 : 0x686868);
        const std::string s = shown_value(row);
        if (s.empty()) continue;
        const int w = width(s);
        text(p, s, kMiddle - w / 2, y + 4, 300, alpha, kFront, bright || !choosing ? 0x808080 : 0x707070);
        if (bright && row != row_name) arrow(p, kMiddle - 78, y + 14, -1, alpha), arrow(p, kMiddle + 76, y + 14, 1, alpha);
    }
    // what the type begins with, on the scale of the whole game
    static constexpr std::uint8_t kBegins[7][4] = {{150, 150, 51, 49}, {135, 165, 58, 42}, {165, 135, 45, 55}, {150, 180, 47, 52}, {140, 140, 43, 44}, {180, 160, 60, 52}, {120, 150, 42, 44}};
    const std::uint8_t *v = kBegins[std::min(value(kType), 6u)];
    const int y = kTop + 11 * kStep + kGap + 40;
    bar(p, "Life", kLeftEdge, y, v[0], 220, 0x707020, alpha), bar(p, "Attack", kLeftEdge + 158, y, v[2], 80, 0x204898, alpha);
    bar(p, "Musou", kLeftEdge, y + 17, v[1], 220, 0x902068, alpha), bar(p, "Defense", kLeftEdge + 158, y + 17, v[3], 80, 0x287830, alpha);
    link(p.start, p.close());
}

}  // namespace

bool on() {
    static const bool there = [] {
        std::FILE *f = os::open(g_options.game_dir + "/editor.bin", "rb");
        if (f) std::fclose(f);
        return f != nullptr;
    }();
    return there && complete_edition() && !dw4ce::chosen().original && figures::here();
}

bool help_text(Cpu &c) {
    constexpr std::uint32_t kSelectFileLine = 44, kLine = kPage + 0x3E0;
    if (!ours_now() || c.r[3].w[0] / 4 != kSelectFileLine || !ld32(kFilePage)) return false;
    static constexpr char kText[] = "\x1bMFPage  \x1bMGSelect File  \x1bMDDelete  \x1bMAEnter  \x1bMBBack";
    for (std::uint32_t i = 0; i < sizeof kText; ++i) st8(kLine + i, static_cast<std::uint8_t>(kText[i]));
    set(c.r[7], kLine);
    return true;
}

bool question(std::uint32_t z, float x0, float y0, float x1, float y1) {
    constexpr std::uint32_t kBox = 0x10000 - 0x308C;  // of the box: x, y, depth, width, height; in front of it what it does, 0 nothing
    if (!here_now()) return false;
    const std::uint32_t at = ld32(kGp - 0x7BD8);
    if (!at || !ld32(at + 0x10000 - 0x30A0)) return false;
    const auto v = [at](std::uint32_t i) { return static_cast<float>(ld32(at + kBox + i * 4)); };
    constexpr float kFrame = 40;  // it lies around the box
    return z >= ld32(at + kBox + 8) && z < ld32(at + kBox + 8) + 8 && x0 >= v(0) - kFrame && x1 <= v(0) + v(3) + kFrame && y0 >= v(1) - kFrame && y1 <= v(1) + v(4) + kFrame;
}

// 0x130140 and 0x130800 are asked for a file, a0 its number: while something is chosen on the page it is read at once
bool reads_now(Cpu &c) {
    if (!g_now) return false;
    const std::uint32_t entry = kFiles + c.r[4].w[0] * 8, sector = ld32(entry), size = ld32(entry + 4), sectors = (size + 2047) / 2048;
    g_now = false;
    const std::uint32_t at = guest(c, 0x12E5D0, {0x40, sectors * 2048});
    g_now = true;
    if (at) disc::read(sector, sectors, g_ram + (at & (kRamSize - 1)));
    set(c.r[2], at);
    return true;
}

// 0x238230, the files of the editor's two people are about to be ordered: they begin as the hero and the princess
std::uint32_t files_wanted(Cpu &) {
    if (!here_now()) return 0;
    const bool ours = on();
    for (std::uint32_t body = 0; body < 2; ++body) figures::show(body, ours ? static_cast<int>(body * 3) : -1), st32(kShown + body * 4, body * 3 + 1);
    st32(kPlace, 0), st32(kLoadedStyle, 0), st32(kReady, 0), st32(kWaiting, 0), st32(kAsked, 0);
    if (ours) begin_new();
    return 0;
}

// 0x61F3C0, SELECT FILE: the officer of the file the cursor stands on is shown
std::uint32_t file_shown(Cpu &c) {
    if (!ours_now()) return 0;
    const std::uint32_t slot = ld8(ld32(kFilePage) + 0x4930);
    if (slot > 3 || !ld8(kSlots + slot * kSlot)) return 0;
    take_from(slot);
    show_person(c, ld8(kSlots + slot * kSlot + 0x1C) == 0x2B);
    return c.r[31].w[0] | kReturn;
}

// 0x620B00, SELECT FILE: a file was chosen. v0: somebody is there. He is opened; somebody new gets a name first
std::uint32_t file_chosen(Cpu &c) {
    if (!ours_now()) return 0;
    const std::uint32_t slot = ld8(ld32(kFilePage) + 0x4930);
    if (!c.r[2].w[0] || slot > 3) return begin_new(), 0;
    take_from(slot);
    st32(kRow, row_model);
    go_to(c, kOurs);
    return ENTER_EDT(0x620D80);
}

// 0x6209FC, SELECT FILE looks at the buttons: square asks whether he shall be deleted for somebody new, which was all the cross could do before
// Left and right turn over to the four files before and behind these (dw4ce_edited.cpp), and so do up and down at the ends.
std::uint32_t file_input(Cpu &c) {
    if (!ours_now()) return 0;
    show_waiting(c);
    const std::uint32_t page = ld32(kFilePage), slot = ld8(page + 0x4930), pressed = ld32(kPressed), moved = ld32(kRepeated);
    if (!(pressed & (kCross | kTriangle | kSquare)) && moved & (kLeft | kRight)) {
        edited::turn_page(c, moved & kLeft ? -1 : 1);
        guest(c, 0x61F3C0, {}), sound(c, 1);
        return ENTER_EDT(0x620D80);
    }
    if (!(pressed & (kCross | kTriangle)) && ((slot == 0 && moved & kUp) || (slot == 3 && moved & kDown && !(moved & kUp)))) return edited::turn_page(c, moved & kUp ? -1 : 1), 0;
    if (!(pressed & kSquare)) return 0;
    if (slot > 3 || !ld8(kSlots + slot * kSlot) || !(ld8(page + 0x4931) >> slot & 1) || !(ld8(page + 0x4932) >> slot & 1)) return 0;
    sound(c, 3), begin_new();
    return ENTER_EDT(0x620B04);
}

// 0x62B820 goes to another page: a0. Where the game would open CHANGE, ours is opened again
std::uint32_t page_wanted(Cpu &c) {
    if (ours_now() && c.r[4].w[0] == kChange) set(c.r[4], kOurs);
    return 0;
}

// 0x61EA20: the page begins
std::uint32_t page_begins(Cpu &c) {
    if (!ours_now()) return 0;
    const std::uint32_t body = body_of(value(kFigure));
    st32(ld32(kGenderPage) + 0x284, body), st32(ld32(kGenderPage) + 0x280, 0);
    if (ld32(kOld) == 1) {  // just opened; the game has emptied the place of the name in between
        const std::uint32_t slot = ld8(ld32(kFilePage) + 0x4930) & 3, name = ld32(kNamePage) + 0x2EE0;
        for (std::uint32_t i = 0; i < 9; ++i) st8(name + i, i < 8 ? ld8(kSlots + slot * kSlot + 0x34 + i) : 0);
        st32(kOld, 2);
    }
    show_person(c, body);
    help(c);
    return 0;
}

void speak_sample(const Cpu &c) {
    if (!g_sample || ++g_sample_age < 8) return;  // whoever is only passing by
    const std::uint32_t number = g_sample;
    g_sample = 0;
    Guest w(c);
    w.arg(0, 6), w.arg(1, number), w.arg(2, w.scratch), w.call(0x1719A0);  // where the line is on the disc: a beginning, sectors from there, bytes
    const std::uint32_t sector = ld32(w.scratch) + ld32(w.scratch + 4), size = std::min(ld32(w.scratch + 8), 1u << 20);
    std::vector<std::uint8_t> file((size + disc::kSector - 1) / disc::kSector * disc::kSector);
    if (file.empty() || !disc::read(sector, static_cast<std::uint32_t>(file.size() / disc::kSector), file.data())) return;
    // The console's sound format: 16 bytes for 28 samples
    static constexpr int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    std::vector<std::int16_t> samples;
    int s1 = 0, s2 = 0;
    for (std::size_t i = 0; i + 16 <= size; i += 16) {
        const int shift = file[i] & 15;
        const auto &f = kFilter[std::min(file[i] >> 4, 4)];
        for (int k = 0; k < 28; ++k) {
            const int n = static_cast<std::int16_t>((file[i + 2 + static_cast<std::size_t>(k / 2)] >> (4 * (k & 1)) & 15) << 12);
            const int s = std::clamp((n >> std::min(shift, 12)) + (s1 * f[0] + s2 * f[1] + 32) / 64, -32768, 32767);
            s2 = s1, s1 = s, samples.push_back(static_cast<std::int16_t>(s));
        }
        if (file[i + 1] & 1) break;
    }
    static const bool log = std::getenv("DW4_EVENTS") != nullptr;
    if (log) std::fprintf(stderr, "[editor] frame %llu: sample %u, %zu samples\n", static_cast<unsigned long long>(frame_count()), number, samples.size());
    play_sound(std::move(samples), 22050, 0.64f * static_cast<float>(std::min<std::uint32_t>(ld8(kLoudness), 15)) / 15.0f);
}

// 0x61E540: a picture of the page, looking at the buttons
std::uint32_t page_input(Cpu &c) {
    if (!ours_now()) return 0;
    show_waiting(c);
    speak_sample(c);
    const std::uint32_t page = ld32(kGenderPage), body = body_shown(), pressed = ld32(kPressed), repeated = ld32(kRepeated), row = ld32(kRow), back = c.r[31].w[0] | kReturn;
    if (ld32(page + 0x290)) return guest(c, 0x62CD40, {body}), back;  // the figures are changing places
    if (pressed & kCross && (row == row_finished || row == row_name)) {
        sound(c, 3);
        for (std::uint32_t b = 0; b < 2; ++b)
            if (row == row_name || b != body) guest(c, 0x62C960, {b, 0});
        go_to(c, row == row_name ? kEnterName : kConfirm);
        return back;
    }
    if (pressed & kTriangle) {
        sound(c, 4);
        for (std::uint32_t b = 0; b < 2; ++b) guest(c, 0x62C960, {b, 0});
        go_to(c, ld32(kOld) ? kSelectFile : kEnterName);
        return back;
    }
    if (repeated & (kUp | kDown)) {
        st32(kRow, (row + (repeated & kUp ? kRows - 1 : 1)) % kRows);
        help(c), sound(c, 1);
        return guest(c, 0x62CD40, {body}), back;
    }
    const std::uint32_t sides = row == row_model ? ld32(kHeld) : repeated;
    if (!(sides & (kLeft | kRight)) || row == row_name || row == row_finished) return guest(c, 0x62CD40, {body}), back;
    const auto step = [&](std::uint32_t v, std::uint32_t n) { put(v, (std::min(value(v), n - 1) + (sides & kLeft ? n - 1 : 1)) % n); };
    if (row == row_model) {
        const bool voice_too = value(kVoice) == voice_with(value(kFigure));
        step(kFigure, kFigureCount);
        if (voice_too) put(kVoice, voice_with(value(kFigure)));
        show_person(c, body ^ 1);
        st32(page + 0x280, 0);
        return 0;  // and the game's own page lets the two change places
    }
    switch (row) {
    case row_colour: step(kColour, 6), guest(c, 0x237490, {body, value(kColour)}); break;
    case row_head: case row_chest: case row_limbs: case row_hip:
        step(kPart + row - row_head, 3), guest(c, 0x237310, {body, row - row_head, value(kPart + row - row_head)});
        break;
    case row_voice: step(kVoice, kVoiceCount), g_sample = kSamples[std::min(value(kVoice), kVoiceCount - 1)], g_sample_age = 0; break;
    case row_type: step(kType, 7); break;
    case row_skill: step(kSkill, 9); break;
    case row_motion: {
        const auto at = static_cast<std::uint32_t>(std::find(kOrder, kOrder + kMovesets, value(kMoves)) - kOrder);
        put(kMoves, kOrder[at >= kMovesets ? 0 : (at + (sides & kLeft ? kMovesets - 1 : 1)) % kMovesets]);
        show_person(c, body);
        break;
    }
    default: break;
    }
    sound(c, 1);
    return guest(c, 0x62CD40, {body}), back;
}

// 0x621F90 makes the picture of what his moves are called (a1), at a2: SWORD 2 for Cao Cao's, nothing for most. It goes out of sight, for the name is written
std::uint32_t file_label(Cpu &c) {
    if (ours_now() && c.r[5].w[0] < kMovesets) st32(c.r[6].w[0], 2000);
    return 0;
}

// 0x620700, SELECT FILE is drawn: whose moves he has
std::uint32_t file_drawn(Cpu &c) {
    if (!ours_now()) return 0;
    const std::uint32_t page = ld32(kFilePage), slot = ld8(page + 0x4930), first = edited::file_at(0);
    Packet p(kPackets + (2 + (ld32(kBuffer) & 1)) * kPacketSize);  // not the page's place: when one becomes the other both are in one picture
    const std::string which = "Files " + std::to_string(first + 1) + " to " + std::to_string(first + 4) + " of " + std::to_string(edited::kShelf);
    text(p, which, 0x262 - width(which), 40, 300, ld8(page + 0x4933), 0xFFC6);
    if (slot <= 3 && ld8(kSlots + slot * kSlot) && ld8(kSlots + slot * kSlot + 0x1E) < kMovesets) {
        const std::string s = name_of(ld8(kSlots + slot * kSlot + 0x1E));
        text(p, s, 0x262 - width(s), 0xC8, 300, ld8(page + 0x4933), 0xFFC6);
    }
    link(p.start, p.close());
    return 0;
}

// 0x61E250 and 0x623C60: the page is drawn, and CONFIRM
std::uint32_t page_drawn(Cpu &c) {
    if (!ours_now()) return 0;
    if (guest(c, 0x61D060, {kOurs})) draw_page(c, ld32(kGenderPage), ld8(ld32(kGenderPage) + 0x28C), true);
    return c.r[31].w[0] | kReturn;
}
std::uint32_t confirm_drawn(Cpu &c) {
    if (!ours_now()) return 0;
    if (guest(c, 0x61D060, {kConfirm})) draw_page(c, ld32(kConfirmPage), ld8(ld32(kConfirmPage) + 0xF33), false);
    return c.r[31].w[0] | kReturn;
}

// 0x2001F0: the editor hands over whom it made. a0 the file, a1 his 64 bytes
std::uint32_t officer_made(Cpu &c) {
    if (!ours_now() || c.r[31].w[0] != 0x62B39C) return 0;
    const Made m{value(kFigure), value(kVoice), value(kType), value(kSkill), value(kColour), {value(kPart), value(kPart + 1), value(kPart + 2), value(kPart + 3)}, value(kMoves)};
    edited::write_made(c.r[5].w[0], c.r[4].w[0], m);
    if (!ld32(kOld) || c.r[4].w[0] > 3) return 0;
    edited::changed(c.r[4].w[0], c.r[5].w[0]);
    return c.r[31].w[0] | kReturn;
}

}  // namespace dw4ce::editor
