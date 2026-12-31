// The six figures of Empires' officer editor in Xtreme Legends: hero, warrior, strategist, princess, amazon and girl.
//
// Both games put an edited officer together in the same way: a body, and four parts with three kinds of each. Xtreme Legends has a man (body 42) and a
// woman (43); for a body there is a row of 25 file numbers, for its parts a table of numbers. At the beginning of a battle the rows of these two bodies
// get the numbers of the figure that takes part (figures.bin, mods/build_figures.py). The numbers from kFirst on are ours: 0x130140 and 0x130800, which
// read a file, find its sector and size in a table, and a number of ours becomes the place of an entry in a table of our own. When both players have
// edited officers with different figures of the same sex, the second one gets the other body.
//
// The first byte behind the name in the 64 bytes of an edited officer says which figure he is (dw4ce_edited.cpp); without it he is the old man or woman.

#include "dw4ce_dw5.hpp"
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_figures.hpp"

#include "ps2/disc.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::figures {

using namespace ps2;

namespace {

constexpr std::uint32_t kFigures = 6, kRow = 25, kParts = 12, kSwingRow = 144, kSwingRows = 3, kFirst = 0x7400, kNothing = 0xAC9;
constexpr std::uint32_t kSectors = 0xF00000;                                              // where our files are on the disc
constexpr std::uint32_t kBodies = kinds::kRows, kPartModels = 0x31B8C0, kPartTextures = 0x31B8F0, kFirstBody = 42;
constexpr std::uint32_t kSwing = 0x36A2F0 - 0x77F8;                                       // pointer to how the hair and clothes of each body swing
constexpr std::uint32_t kGameTable = 0x453320, kTable = 0x50F1000;                        // sector and size of each file: the game's, ours
constexpr std::uint32_t kSwingKept = 0x50F2000, kKeptMark = kSwingKept - 16, kMark = 0x46344544;  // the two bodies' own values
constexpr std::uint32_t kSlots = 0x464578, kSlot = 64, kFigure = 0x3D;
constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerInBattle = 0x198, kPlayerNumber = 0x19A, kPlayersHere = 0x3626CC;
constexpr std::uint32_t kRecords = 0x362678, kRecordCount = 0x36267C, kRecordSize = 24, kRecordBody = 4;

constexpr std::uint32_t kVoice = 0x3E, kRecordVoice = 3, kManVoice = 42, kFirstOfficerVoice = 44, kToneSectors = 0xF40000, kFirstLine = 9200;
constexpr std::uint32_t kTones = 0x5120000, kTexts = kTones + 0x100, kTextRoom = 0x2000;  // which of the four voices 42 and 43 are in this battle (0: themselves), and their lines
constexpr std::uint32_t kVoicesHere = 0x4DD870, kLists[3] = {0x4FE350, 0x4FE310, 0x4FE2D0};  // the voices in this battle, and for each of them a list of lines, in three kinds

struct Figures {
    std::uint16_t rows[kFigures][kRow]{}, models[kFigures][kParts]{}, textures[kFigures][kParts]{};
    std::uint8_t swing[kFigures][kSwingRows * kSwingRow]{};
    std::vector<std::uint32_t> files;  // sector and size
};

std::vector<std::uint8_t> whole_file(const char *name) {
    std::vector<std::uint8_t> file;
    if (std::FILE *in = os::open(g_options.game_dir + "/" + name, "rb")) {
        std::fseek(in, 0, SEEK_END);
        file.resize(static_cast<std::size_t>(std::ftell(in)));
        std::fseek(in, 0, SEEK_SET);
        if (std::fread(file.data(), 1, file.size(), in) != file.size()) file.clear();
        std::fclose(in);
    }
    return file;
}

const Figures &figures() {
    static const Figures figures = [] {
        Figures f;
        std::vector<std::uint8_t> file = whole_file("figures.bin");
        std::uint32_t head[4]{};
        constexpr std::size_t kNumbers = sizeof head + sizeof f.rows + sizeof f.models + sizeof f.textures + 8, kFiles = kNumbers + sizeof f.swing;
        if (file.size() > kFiles) std::memcpy(head, file.data(), sizeof head);
        if (head[0] != kMark || head[1] != 1 || head[2] != kFirst || head[3] > 0x200 || file.size() < kFiles + head[3] * 8) {
            std::fprintf(stderr, "[figures] no figures.bin: edited officers are the man or the woman\n");
            return f;
        }
        const std::uint8_t *at = file.data() + sizeof head;
        std::memcpy(f.rows, at, sizeof f.rows), at += sizeof f.rows;
        std::memcpy(f.models, at, sizeof f.models), at += sizeof f.models;
        std::memcpy(f.textures, at, sizeof f.textures);
        std::memcpy(f.swing, file.data() + kNumbers, sizeof f.swing);
        f.files.resize(head[3] * 2);
        std::memcpy(f.files.data(), file.data() + kFiles, f.files.size() * 4);
        disc::add_extra(kSectors, std::move(file));
        return f;
    }();
    return figures;
}

// The voices: savage, calm, mild and innocent (mods/build_tones.py)
struct Tones {
    std::uint32_t each = 0, counts[3]{};
    std::vector<std::uint32_t> cries, lines;  // sector and size of the description and of the sound; for each line its text, sector and size
    std::vector<char> texts;
};
const Tones &tones() {
    static const Tones tones = [] {
        Tones t;
        std::vector<std::uint8_t> file = whole_file("tones.bin");
        std::uint32_t head[8]{};
        if (file.size() > sizeof head) std::memcpy(head, file.data(), sizeof head);
        const std::uint32_t each = head[3], n = 4 * each;
        const std::size_t table = sizeof head + 64, texts = table + n * 12;
        if (head[0] != 0x54344544 || head[1] != 1 || head[2] != 4 || each > 63 || head[4] + head[5] + head[6] != each || head[7] != kFirstLine || file.size() < texts + 0x800) {
            std::fprintf(stderr, "[figures] no tones.bin: edited officers speak like the man or the woman\n");
            return t;
        }
        t.each = each, std::memcpy(t.counts, head + 4, sizeof t.counts);
        t.cries.resize(16), std::memcpy(t.cries.data(), file.data() + sizeof head, 64);
        t.lines.resize(n * 3), std::memcpy(t.lines.data(), file.data() + table, n * 12);
        t.texts.assign(file.begin(), file.begin() + t.cries[0] * 2048);
        disc::add_extra(kToneSectors, std::move(file));
        return t;
    }();
    return tones;
}

// The game asks for the place of a recording: a base, an offset (in sectors) and a size, to a2
std::uint32_t recording(Cpu &c, std::uint32_t sector, std::uint32_t size) {
    static const bool log = std::getenv("DW4_EVENTS") != nullptr;
    if (log) std::fprintf(stderr, "[figures] frame %llu: a recording of %u bytes from sector %u of tones.bin\n", static_cast<unsigned long long>(frame_count()), size, sector);
    const std::uint32_t out = c.r[6].w[0];
    st32(out, kToneSectors), st32(out + 4, sector), st32(out + 8, size);
    return c.r[31].w[0] | 1u;
}

void row(std::uint32_t at, const std::uint16_t *from, std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; ++i) st16(at + i * 2, from[i]);
}

// The numbers the program has itself for the man (0) and the woman (1), for either body
void own_rows(std::uint32_t body, std::uint32_t sex) {
    const auto n = [](std::uint32_t v) { return static_cast<std::uint16_t>(v); };
    std::uint16_t files[kRow], models[kParts], textures[kParts];
    for (std::uint32_t i = 0; i < 6; i += 2) files[i] = n(1382 + sex * 3), files[i + 1] = n(kNothing);
    for (std::uint32_t i = 6; i < 24; i += 3) files[i] = n(1383 + sex * 3), files[i + 1] = n(1682 + sex), files[i + 2] = n(kNothing);
    files[24] = n(1384 + sex * 3);
    for (std::uint32_t i = 0; i < kParts; ++i) models[i] = n(1944 + sex * 24 + i), textures[i] = n(1956 + sex * 24 + i);
    row(kBodies + (kFirstBody + body) * kRow * 2, files, kRow);
    row(kPartModels + body * kParts * 2, models, kParts), row(kPartTextures + body * kParts * 2, textures, kParts);
}

}  // namespace

bool here() { return !figures().files.empty(); }

int of_slot(std::uint32_t i) {
    const std::uint8_t v = ld8(kSlots + i * kSlot + kFigure);
    return ld8(kSlots + i * kSlot) && (v & 0x80) && (v & 0x7F) <= kWoman && here() && !chosen().original ? v & 0x7F : -1;
}

void show(std::uint32_t body, int figure) {
    const std::uint32_t swing = ld32(kSwing), rows = kSwingRows * kSwingRow;
    if (swing && ld32(kKeptMark) != kMark) {
        for (std::uint32_t i = 0; i < rows * 2; ++i) st8(kSwingKept + i, ld8(swing + kFirstBody * rows + i));
        st32(kKeptMark, kMark);
    }
    const bool own = figure < 0 || figure >= kMan;
    const std::uint32_t sex = figure < 0 ? body : figure == kWoman;
    if (own) own_rows(body, sex);
    else {
        const Figures &f = figures();
        for (std::uint32_t i = 0; i < f.files.size(); i += 2) st32(kTable + i * 4, kSectors + f.files[i]), st32(kTable + i * 4 + 4, f.files[i + 1]);
        row(kBodies + (kFirstBody + body) * kRow * 2, f.rows[figure], kRow);
        row(kPartModels + body * kParts * 2, f.models[figure], kParts), row(kPartTextures + body * kParts * 2, f.textures[figure], kParts);
    }
    for (std::uint32_t i = 0; i < rows && swing; ++i) st8(swing + (kFirstBody + body) * rows + i, own ? ld8(kSwingKept + sex * rows + i) : figures().swing[figure][i]);
}

void rows_here() {
    for (std::uint32_t i = 0; i < kinds::kGameBodies * kinds::kRowSize; i += 2) st16(kinds::kRows + i, ld16(kinds::kRowsWere + i));
}

void dress(int figure) {
    const Figures &f = figures();
    for (std::uint32_t i = 0; i < f.files.size(); i += 2) st32(kTable + i * 4, kSectors + f.files[i]), st32(kTable + i * 4 + 4, f.files[i + 1]);
    const std::uint32_t body = kinds::kFirstFigure + static_cast<std::uint32_t>(figure), swing = ld32(kSwing);
    row(kBodies + body * kRow * 2, f.rows[figure], kRow);
    if (!swing) return;
    if (swing != kinds::kSwing) {
        for (std::uint32_t i = 0; i < kinds::kGameSwings * kinds::kSwingSize; ++i) st8(kinds::kSwing + i, ld8(swing + i));
        st32(kSwing, kinds::kSwing);
    }
    for (std::uint32_t i = 0; i < kSwingRow; ++i) st8(kinds::kSwing + (88 + body) * kSwingRow + i, f.swing[figure][i]);
}

Parts parts_become(std::uint32_t body, int figure) {
    Parts was;
    const std::uint32_t models = kPartModels + body * kParts * 2, textures = kPartTextures + body * kParts * 2;
    for (std::uint32_t i = 0; i < kParts; ++i) was.models[i] = ld16(models + i * 2), was.textures[i] = ld16(textures + i * 2);
    row(models, figures().models[figure], kParts), row(textures, figures().textures[figure], kParts);
    return was;
}
void parts_back(std::uint32_t body, const Parts &was) { row(kPartModels + body * kParts * 2, was.models, kParts), row(kPartTextures + body * kParts * 2, was.textures, kParts); }

void battle() {
    int shown[2] = {-1, -1};
    bool taken[2] = {}, speaks[2] = {};
    st32(kTones, 0), st32(kTones + 4, 0);
    for (std::uint32_t player = 0; player < 2; ++player) {
        const std::uint32_t at = kPlayers + player * kPlayerSize, i = ld8(at + kPlayerNumber) - kFirstBody, record = ld16(at + kPlayerInBattle);
        if (!(ld32(kPlayersHere) >> player & 1) || i >= 4 || !ld32(kRecords) || record >= ld32(kRecordCount) + 16) continue;
        const int marked = of_slot(i), figure = marked >= 0 ? marked : ld8(kSlots + i * kSlot + 0x1C) == kFirstBody + 1 ? kWoman : kMan;
        std::uint32_t body = figure >= kMan ? figure == kWoman : figure >= 3;
        if (taken[body] && shown[body] != figure) body ^= 1;
        taken[body] = true, shown[body] = figure;
        st8(ld32(kRecords) + record * kRecordSize + kRecordBody, static_cast<std::uint8_t>(kFirstBody + body));
        if (marked < 0) continue;
        // his voice: fiery is the man's (42), active the woman's (43), the others are ours, in the place of one of those
        static constexpr std::uint8_t kPlace[8] = {0, 0, 0, 1, 1, 1, 0, 0}, kTone[8] = {0, 1, 2, 0, 3, 4, 0, 0};
        const std::uint32_t v = ld8(kSlots + i * kSlot + kVoice) & 15;
        if (v >= 6) {  // or one of the six of all the officers, who speak with it as they do (dw4ce_officer_moves.cpp)
            st8(ld32(kRecords) + record * kRecordSize + kRecordVoice, static_cast<std::uint8_t>(kFirstOfficerVoice + std::min(v - 6, 5u)));
            std::fprintf(stderr, "[figures] player %u is figure %d of the editor, as body %u, with the officers' voice %u\n", player + 1, figure, kFirstBody + body, v - 5);
            continue;
        }
        const std::uint32_t tone = tones().each ? kTone[v] : 0;
        std::uint32_t voice = kPlace[v];
        if (speaks[voice] && ld32(kTones + voice * 4) != tone) voice ^= 1;
        speaks[voice] = true, st32(kTones + voice * 4, tone);
        st8(ld32(kRecords) + record * kRecordSize + kRecordVoice, static_cast<std::uint8_t>(kManVoice + voice));
        std::fprintf(stderr, "[figures] player %u is figure %d of the editor, as body %u, with voice %u as %u\n", player + 1, figure, kFirstBody + body, v, kManVoice + voice);
    }
    for (std::uint32_t body = 0; body < 2; ++body) show(body, shown[body]);
    dw5::voices(speaks[0], speaks[1]);
}

// Where the texture of an edited officer's part lies in the memory of the graphics chip (first: the record of the first part, step: from one to the next).
// The game leaves 0x80 blocks for the body and puts one part right behind the other. The figures of Empires have smaller bodies, and parts of half a page
// (128 x 64), and a page is not filled from the top: two of them in one page overwrite each other. So Empires begins every part with a new page and asks
// a table for the size of the body. Body and parts together are always 0x180 blocks; for the old man and woman it comes to what the game does.
std::uint32_t place_of(std::uint32_t first, std::uint32_t step, std::uint32_t part) {
    constexpr std::uint32_t kPicture = 0x10, kMagic = 0x20336D74, kBegin = 0x2F00, kAll = 0x180, kPage = 0x20;  // "tm3 "
    std::uint32_t parts = 0, before = 0;
    for (std::uint32_t i = 0; i < 4; ++i) {
        const std::uint32_t picture = ld32(first + i * step + kPicture);
        if (!picture || ld32(picture) != kMagic) return 0;
        const std::uint32_t blocks = ld32(picture + 4) * ld32(picture + 8) / 256;
        parts += blocks;
        if (i < part) before += (blocks + kPage - 1) / kPage * kPage;
    }
    return part < 4 && parts < kAll ? kBegin + kAll - parts + before : 0;
}

// 0x20F3B0, somebody with his four parts. s0: which part, s3: its record, s1: the place
std::uint32_t part_placed(Cpu &c) {
    if (const std::uint32_t place = place_of(c.r[19].w[0] - c.r[16].w[0] * 0x80, 0x80, c.r[16].w[0])) c.r[17].d[0] = place;
    return 0;
}

// 0x20F670, the editor has all three kinds of each part. s0: which part, s5: which kind, s4: its record, s2: the place
std::uint32_t parts_placed(Cpu &c) {
    if (const std::uint32_t place = place_of(c.r[20].w[0] - (c.r[16].w[0] * 3 + c.r[21].w[0]) * 0x80, 3 * 0x80, c.r[16].w[0])) c.r[18].d[0] = place;
    return 0;
}

std::uint32_t tone_of(std::uint32_t voice) { return voice - kManVoice < 2 && tones().each ? std::min(ld32(kTones + (voice - kManVoice) * 4), 4u) : 0; }

std::uint32_t tone_cries(Cpu &c, std::uint32_t voice, std::uint32_t which) {
    const std::uint32_t *at = tones().cries.data() + (tone_of(voice) - 1) * 4 + which * 2;
    return recording(c, at[0], at[1]);
}

std::uint32_t tone_line(Cpu &c, std::uint32_t number) {
    const std::uint32_t tone = (number - kFirstLine) / 64, k = (number - kFirstLine) % 64;
    if (number < kFirstLine || tone > 3 || k >= tones().each) return 0;
    const std::uint32_t *at = tones().lines.data() + (tone * tones().each + k) * 3;
    return at[0] ? recording(c, at[1], at[2]) : 0;
}

// 0x1ABF30: the lines of everybody in this battle are in their lists, addresses of texts
std::uint32_t lines_listed(Cpu &) {
    for (std::uint32_t i = 0; i < 16 && ld8(kVoicesHere + i) != 0xFF; ++i) {
        const std::uint32_t voice = ld8(kVoicesHere + i);
        if (dw5::speaks(voice)) {
            dw5::listed(voice, {ld32(kLists[0] + i * 4), ld32(kLists[1] + i * 4), ld32(kLists[2] + i * 4)});
            continue;
        }
        static const char *all = std::getenv("DW4_TONE_ALL");  // for tests: everybody in the battle speaks with this voice (1 to 4)
        const std::uint32_t tone = all && tones().each ? std::clamp(std::atoi(all), 1, 4) : tone_of(voice);
        if (!tone) continue;
        std::uint32_t to = kTexts + (all ? i : voice - kManVoice) * kTextRoom;
        for (std::uint32_t list = 0, k = 0; list < 3; ++list)
            for (std::uint32_t n = 0, at = ld32(kLists[list] + i * 4); n < tones().counts[list]; ++n, ++k) {
                const std::uint32_t text = tones().lines[((tone - 1) * tones().each + k) * 3];
                if (!text || !at) continue;
                st32(at + n * 4, to);
                for (const char *s = tones().texts.data() + text;; ++s) {
                    st8(to++, static_cast<std::uint8_t>(*s));
                    if (!*s) break;
                }
            }
    }
    return 0;
}

bool file(std::uint32_t &number) {
    const std::uint32_t n = number & 0xFFFF;
    if (n < kFirst || n - kFirst >= figures().files.size() / 2) return false;
    number = (kTable - kGameTable) / 8 + (n - kFirst);
    return true;
}

}  // namespace dw4ce::figures
