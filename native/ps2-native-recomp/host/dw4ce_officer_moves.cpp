// What a played officer has from Empires: the moves of a playable character and a voice of his own.
//
// Xtreme Legends has the officers only for the computer, so it left out what only a player does: the jump charge, deflecting a blow, getting on and off
// a horse, the longer strings. In Empires they are playable and have all of it, on the same skeletons and in files of the same kind.
//
// Moves. A fighting style is a row of 20 bytes at 0x31CE50: eight bytes of kinds and the numbers of its six files. When a battle is made and an officer
// takes part, the rows of the officers' styles get the files of Empires (mods/build_moves.py), which have numbers from kFirstFile on; otherwise they are
// what they were. Everybody with the same style in that battle has them, as in Empires. The game changes the tables in place once they are loaded, so
// they are copied anew every time.
//
// Voice. The six voices of the officers (44 to 49) have one cry each in Xtreme Legends. In Empires they have the eleven of a character, among them those
// of the Musou attacks (mods/build_voices.py). The game reads them like a piece of the disc, from sector kSectors on.
//
// What he says are the game's own lines ("Enemy officer defeated!", the calls to a duel), at the moments it has for them. Up to 1.8.1 Empires' call for the
// beginning of a battle and its 32 remarks were added (strongholds, reinforcements, how the battle stands): they belong to Empires' kind of battle, and are gone.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_swguards.hpp"
#include "dw4ce_swlead.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_dw5.hpp"

#include "ps2/disc.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::officers {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u;

constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerRecord = 0x196, kPlayerInBattle = 0x198, kPlayerNumber = 0x19A, kPlayerSide = 0x19C;
constexpr std::uint32_t kPlayersHere = 0x3626CC, kRecords = 0x362678, kRecordCount = 0x36267C, kRecordSize = 24, kRecordVoice = 3, kRecordStyle = 6;
constexpr std::uint32_t kSquadCounts = 0x3626A8, kSquadLists = 0x3626B0, kPlanLists = 0x3626A0;
constexpr std::uint32_t kStyles = swguards::kStyleRows, kStyleSize = 20;

// our own memory: the files, and behind them a line that is about to be said and what has been said in this battle
constexpr std::uint32_t kFiles = 0x5080000, kFilesSize = 0x70000;
constexpr std::uint32_t kCriesLoaded = kFiles + kFilesSize + 0x220;  // one bit for each voice whose own cries are in the sound memory
constexpr std::uint32_t kStyleGiven = kCriesLoaded + 4;  // for each player the record whose style was changed, and what it was
constexpr std::uint32_t kFirstFile = 0x7000, kSectors = 0xE00000, kFirstVoice = 44;

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t player_at(std::uint32_t player) { return kPlayers + player * kPlayerSize; }
std::uint32_t record_at(std::uint32_t record) { return ld32(kRecords) + record * kRecordSize; }

std::vector<std::uint8_t> read_file(const char *name, std::uint32_t magic, std::uint32_t version) {
    std::vector<std::uint8_t> data;
    const std::string path = g_options.game_dir + "/" + name;
    std::FILE *f = os::open(path, "rb");
    if (!f) return std::fprintf(stderr, "[officers] no %s: played officers do without what it has\n", path.c_str()), data;
    std::fseek(f, 0, SEEK_END);
    data.resize(static_cast<std::size_t>(std::ftell(f)));
    std::fseek(f, 0, SEEK_SET);
    const bool good = std::fread(data.data(), 1, data.size(), f) == data.size();
    std::fclose(f);
    std::uint32_t head[2]{};
    if (good && data.size() >= 24) std::memcpy(head, data.data(), sizeof head);
    if (head[0] != magic || head[1] != version) data.clear();
    return data;
}

// ---------------------------------------------------------------- the moves

struct Row { std::uint32_t style; std::uint8_t is[kStyleSize], was[kStyleSize]; };
struct Place { std::uint32_t at, size, address; };
struct Moves {
    std::vector<std::uint8_t> file;
    std::vector<Place> places;
    std::vector<Row> rows;
    std::uint32_t names = 0;
};

const Moves &moves() {
    static const Moves moves = [] {
        Moves m;
        m.file = read_file("moves.bin", 0x4D344544, 2);  // build_moves.py's
        if (m.file.empty()) return m;
        const auto word = [&](std::size_t at) { std::uint32_t v = 0; if (at + 4 <= m.file.size()) std::memcpy(&v, m.file.data() + at, 4); return v; };
        const std::uint32_t rows = word(12), files = word(16);
        m.names = word(8);
        std::size_t at = 24 + m.names * 4;
        std::uint32_t next = kFiles;
        bool good = word(20) == kFirstFile && rows <= 16 && files <= 64 && at + rows * 44 + files * 8 <= m.file.size();
        for (std::uint32_t i = 0; good && i < rows; ++i, at += 44) {
            Row row{word(at), {}, {}};
            std::memcpy(row.is, m.file.data() + at + 4, kStyleSize), std::memcpy(row.was, m.file.data() + at + 24, kStyleSize);
            m.rows.push_back(row);
        }
        for (std::uint32_t i = 0; good && i < files; ++i, at += 8) {
            const Place p{word(at), word(at + 4), next};
            next += (p.size + 0x7F) & ~0x7Fu;
            good = std::size_t{p.at} + p.size <= m.file.size() && next <= kFiles + kFilesSize;
            m.places.push_back(p);
        }
        if (!good) m = Moves{};
        return m;
    }();
    return moves;
}

// Is an officer among those who play this battle? They are numbers 47 and 48; the mask says who takes part.
bool officer_plays(std::uint32_t player) { return (ld32(kPlayersHere) >> player & 1) && officer(ld8(player_at(player) + kPlayerNumber)); }

// Nine of the officers have a style that is like one of these, but without anything for a player (46, 50 and 52). Empires gives them the one after it.
bool for_others_only(std::uint32_t style) { return style == 46 || style == 50 || style == 52; }

}  // namespace

std::uint32_t moves_wanted(Cpu &c) {  // 0x1CBC80: the styles this battle needs are about to be put together
    figures::battle();
    dw5::battle();
    unique::battle(c);
    const bool wanted = officer_plays(0) || officer_plays(1);
    for (const Row &row : moves().rows)
        for (std::uint32_t k = 0; k < kStyleSize; ++k) st8(kStyles + row.style * kStyleSize + k, wanted ? row.is[k] : row.was[k]);
    if (!moves().rows.empty() && ld32(kRecords))
        for (std::uint32_t player = 0; player < 2; ++player) {
            // the record he has in this battle may be the one of the battlefield, and that must be as it was for the next one
            if (const std::uint32_t was = ld32(kStyleGiven + player * 4)) {
                const std::uint32_t at = record_at(was >> 8) + kRecordStyle;
                if ((was >> 8) < ld32(kRecordCount) && ld8(at) == (was & 0xFF) + 1) st8(at, static_cast<std::uint8_t>(was));
                st32(kStyleGiven + player * 4, 0);
            }
        }
    for (std::uint32_t player = 0; player < 2 && wanted && !moves().rows.empty(); ++player) {
        const std::uint32_t record = ld16(player_at(player) + kPlayerInBattle);
        if (!officer_plays(player) || record >= ld32(kRecordCount) + 16) continue;
        const std::uint32_t at = record_at(record) + kRecordStyle, style = ld8(at);
        if (for_others_only(style)) st32(kStyleGiven + player * 4, record << 8 | style), st8(at, static_cast<std::uint8_t>(style + 1));
    }
    if (wanted && !moves().rows.empty()) std::fprintf(stderr, "[officers] the moves of Empires are in this battle\n");
    return 0;
}

// Each entry of an officer's attacks says for whom it is: 1 for one who leads nobody, 2 for one below the highest rank, 4 for the highest. The rank is that
// of a commander the computer plays. In Empires a player's is always 0, and the entries for a rank below the highest are the ones with everything a
// player can do; those for the others lack the jump charge, for example.
std::uint32_t rank_of(Cpu &c) {  // 0x1C8B00: a0 the person; the rank, or 7 for one who leads nobody
    constexpr std::uint32_t kAttacks = 14;  // where a row has the number of the file with the attacks
    if (c.r[4].w[0] > 1 || !officer_plays(c.r[4].w[0]) || dw5::is(ld16(player_at(c.r[4].w[0]) + kPlayerInBattle)) || moves().rows.empty() || ld16(kStyles + moves().rows[0].style * kStyleSize + kAttacks) < kFirstFile) return 0;
    set(c.r[2], 0);
    return c.r[31].w[0] | kReturn;
}

// a0 the number of a file: read it, at once or when the disc is free, and say where it is going to be
std::uint32_t file_wanted(Cpu &c) {  // 0x130140 and 0x130800
    const std::uint32_t number = c.r[4].w[0] & 0xFFFF;
    static const bool log = std::getenv("DW4_FILES") != nullptr;  // DW4_FILES=1: which files (one less than in the .IDX) are asked for, and by whom
    if (log) std::fprintf(stderr, "[file] f%llu %u from %X (s0-s5 %X %X %X %X %X %X)\n", static_cast<unsigned long long>(frame_count()), number, c.r[31].w[0], c.r[16].w[0], c.r[17].w[0], c.r[18].w[0], c.r[19].w[0], c.r[20].w[0], c.r[21].w[0]);
    if (std::uint32_t ours = number; dw2::file(c, ours, c.r[31].w[0])) return set(c.r[4], ours), 0;
    if (std::uint32_t figure = number; figures::file(figure) || dw5::file(figure) || swguards::file(figure) || swlead::file(figure)) return set(c.r[4], figure), editor::reads_now(c) ? c.r[31].w[0] | kReturn : 0;
    if (number < kFirstFile || number - kFirstFile >= moves().places.size()) return editor::reads_now(c) ? c.r[31].w[0] | kReturn : 0;
    const Place &p = moves().places[number - kFirstFile];
    for (std::uint32_t i = 0; i < p.size; ++i) st8(p.address + i, moves().file[p.at + i]);
    set(c.r[2], p.address);
    return c.r[31].w[0] | kReturn;
}

std::uint32_t file_freed(Cpu &c) {  // 0x12E4B0: a0 a piece of memory that is not needed any more
    const std::uint32_t at = c.r[4].w[0] & 0x1FFFFFFF;
    return at >= kFiles && at < kFiles + kFilesSize ? c.r[31].w[0] | kReturn : 0;
}

// What an officer begins with, as in Empires: life, Musou, attack and defence
bool begins_with(std::uint32_t name, std::uint8_t (&values)[4]) {
    const std::uint8_t *his = name < moves().names ? moves().file.data() + 24 + name * 4 : nullptr;
    if (!his || !his[0]) return false;  // (until 1.8.1 the four zeros were taken: Yu Ji and nine others began without any life)
    std::memcpy(values, his, 4);
    return true;
}

// ---------------------------------------------------------------- the voice

namespace {

struct Recording { std::uint32_t sector, size; };
struct Voices {
    std::vector<Recording> cries;  // for each voice the description and the sound
    std::uint32_t voices = 0;
};

const Voices &voices() {
    static const Voices voices = [] {
        Voices v;
        std::vector<std::uint8_t> file = read_file("voices.bin", 0x56344544, 1);  // build_voices.py's
        if (file.empty()) return v;
        const auto word = [&](std::size_t at) { std::uint32_t w = 0; if (at + 4 <= file.size()) std::memcpy(&w, file.data() + at, 4); return w; };
        const std::uint32_t count = word(8);
        if (count > 16 || 16 + count * 16 > file.size()) return v;
        std::size_t at = 16;
        for (std::uint32_t i = 0; i < count * 2; ++i, at += 8) v.cries.push_back({word(at), word(at + 4)});
        v.voices = count;
        disc::add_extra(kSectors, std::move(file));
        return v;
    }();
    return voices;
}

// The game asks for a base, an offset (in sectors) and a size
std::uint32_t recording(Cpu &c, const Recording &r) {
    const std::uint32_t out = c.r[6].w[0];
    st32(out, kSectors), st32(out + 4, r.sector), st32(out + 8, r.size);
    return c.r[31].w[0] | kReturn;
}

}  // namespace

bool speaks_as_officer(std::uint32_t player) {
    if (officer_plays(player)) return true;
    const std::uint32_t at = player_at(player), number = ld8(at + kPlayerNumber);
    return (ld32(kPlayersHere) >> player & 1) && number >= 42 && number < 46 && ld8(record_at(ld16(at + kPlayerInBattle)) + kRecordVoice) - kFirstVoice < 6;
}

bool own_cries(std::uint32_t voice) { return voice - kFirstVoice < voices().voices; }
bool cries_loaded(std::uint32_t voice) { return own_cries(voice) && (ld32(kCriesLoaded) >> (voice - kFirstVoice) & 1); }

std::uint32_t cries_description(Cpu &c, std::uint32_t voice) { return recording(c, voices().cries[(voice - kFirstVoice) * 2]); }
std::uint32_t cries_sound(Cpu &c, std::uint32_t voice) {
    st32(kCriesLoaded, ld32(kCriesLoaded) | 1u << (voice - kFirstVoice));
    return recording(c, voices().cries[(voice - kFirstVoice) * 2 + 1]);
}

// DW4_EVENTS=1 prints which line is said, and every event before the game makes messages of it
void line_said(std::uint32_t number) {
    static const bool log = std::getenv("DW4_EVENTS") != nullptr;
    if (log) std::fprintf(stderr, "[event] frame %llu: line %u is said\n", static_cast<unsigned long long>(frame_count()), number);
}
std::uint32_t event_next(Cpu &c) {  // 0x19D0C0: a0 its place in the ring
    constexpr std::uint32_t kEvents = 0x4FDD60;
    static const bool log = std::getenv("DW4_EVENTS") != nullptr;
    if (const std::uint32_t event = log ? ld32(kEvents + c.r[4].w[0] * 4) : 0)
        std::fprintf(stderr, "[event] frame %llu: %u, %u %u %u\n", static_cast<unsigned long long>(frame_count()), event & 0xFF, event >> 8 & 0xFF, event >> 16 & 0xFF, event >> 24);
    return 0;
}

}  // namespace dw4ce::officers
