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
// of the Musou attacks, a call for the beginning of a battle and 32 remarks (mods/build_voices.py). The game reads them like a piece of the disc, from
// sector kSectors on. A line is asked for by its number in the text (@0406); the game has fewer than 9000, and ours are kFirstLine and up.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_figures.hpp"
#include "dw4ce_guest.hpp"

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
constexpr std::uint32_t kStyles = 0x31CE50, kStyleSize = 20;

// our own memory: the files, and behind them a line that is about to be said and what has been said in this battle
constexpr std::uint32_t kFiles = 0x5080000, kFilesSize = 0x70000, kText = kFiles + kFilesSize, kTold = kText + 0x200;
constexpr std::uint32_t kCriesLoaded = kTold + 0x20;  // one bit for each voice whose own cries are in the sound memory
constexpr std::uint32_t kStyleGiven = kCriesLoaded + 4;  // for each player the record whose style was changed, and what it was
constexpr std::uint32_t kFirstFile = 0x7000, kSectors = 0xE00000, kFirstLine = 9000, kFirstVoice = 44;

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
    if (c.r[4].w[0] > 1 || !officer_plays(c.r[4].w[0]) || moves().rows.empty() || ld16(kStyles + moves().rows[0].style * kStyleSize + kAttacks) < kFirstFile) return 0;
    set(c.r[2], 0);
    return c.r[31].w[0] | kReturn;
}

// a0 the number of a file: read it, at once or when the disc is free, and say where it is going to be
std::uint32_t file_wanted(Cpu &c) {  // 0x130140 and 0x130800
    const std::uint32_t number = c.r[4].w[0] & 0xFFFF;
    static const bool log = std::getenv("DW4_FILES") != nullptr;  // DW4_FILES=1: which files (one less than in the .IDX) are asked for, and by whom
    if (log) std::fprintf(stderr, "[file] f%llu %u from %X (s0-s5 %X %X %X %X %X %X)\n", static_cast<unsigned long long>(frame_count()), number, c.r[31].w[0], c.r[16].w[0], c.r[17].w[0], c.r[18].w[0], c.r[19].w[0], c.r[20].w[0], c.r[21].w[0]);
    if (std::uint32_t figure = number; figures::file(figure)) return set(c.r[4], figure), editor::reads_now(c) ? c.r[31].w[0] | kReturn : 0;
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
    if (name >= moves().names) return false;
    std::memcpy(values, moves().file.data() + 24 + name * 4, 4);
    return values[0] != 0;
}

// ---------------------------------------------------------------- the voice

namespace {

struct Recording { std::uint32_t sector, size; };
struct Line { std::string text; Recording is; };
struct Voices {
    std::vector<Recording> cries;  // for each voice the description and the sound
    std::vector<Line> lines;       // for each voice the remarks, and last the call
    std::uint32_t voices = 0, each = 0;
};

const Voices &voices() {
    static const Voices voices = [] {
        Voices v;
        std::vector<std::uint8_t> file = read_file("voices.bin", 0x56344544, 1);  // build_voices.py's
        if (file.empty()) return v;
        const auto word = [&](std::size_t at) { std::uint32_t w = 0; if (at + 4 <= file.size()) std::memcpy(&w, file.data() + at, 4); return w; };
        const std::uint32_t count = word(8), each = word(12);
        if (count > 16 || each > 64 || 16 + count * 16 + count * each * 12 > file.size()) return v;
        std::size_t at = 16;
        for (std::uint32_t i = 0; i < count * 2; ++i, at += 8) v.cries.push_back({word(at), word(at + 4)});
        for (std::uint32_t i = 0; i < count * each; ++i, at += 12) {
            const std::uint32_t text = word(at);
            Line line{{}, {word(at + 4), word(at + 8)}};
            for (std::size_t k = text; k < file.size() && file[k] && line.text.size() < 200; ++k) line.text += static_cast<char>(file[k]);
            v.lines.push_back(std::move(line));
        }
        v.voices = count, v.each = each;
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

std::uint32_t g_line = 0;  // which line the message that is being shown has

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
std::uint32_t line_sound(Cpu &c, std::uint32_t number) {
    static const bool log = std::getenv("DW4_EVENTS") != nullptr;
    if (log) std::fprintf(stderr, "[event] frame %llu: line %u is said\n", static_cast<unsigned long long>(frame_count()), number);
    if (number < kFirstLine || number - kFirstLine >= voices().lines.size()) return 0;
    return recording(c, voices().lines[number - kFirstLine].is);
}

// The game has a kind of message for a commander who speaks up (9), and an event that shows it for the player at the beginning of a battle (0x14), which
// nothing in it ever sets off. A played officer says his lines with it. An event is a word in a ring of 32, its number in the first byte; ours has the
// line and the commander behind it, and hands them on to the message.
namespace {

constexpr std::uint32_t kEvents = 0x4FDD60, kNextEvent = 0x362A40, kMessages = 0x4FDDE0, kNothing = 0xFFFFFFFFu;
constexpr std::uint32_t kSpeaks = 0x14, kCommanderSpeaks = 9;
constexpr std::uint32_t kStoryOnly = 0x362A44;  // set by the script of some story battles: nobody but the story speaks
constexpr std::uint32_t kAnnounce = 0x17C140;  // (place, 1 an event, 1, how urgent): what is said next; who fights whom has 2, news 4, what cannot wait 6 or 9

// The place of a player among the commanders of his side, or -1
int commander(std::uint32_t player) {
    const std::uint32_t at = player_at(player), side = ld8(at + kPlayerSide) & 1, count = ld32(kSquadCounts + side * 4), list = ld32(kSquadLists + side * 4), plans = ld32(kPlanLists + side * 4);
    if (!list || !plans || count > 255) return -1;  // the message has a byte for it
    for (std::uint32_t i = 0; i < count; ++i)
        if (ld16(plans + ld8(list + i * 16) * 12 + 2) == ld16(at + kPlayerInBattle)) return static_cast<int>(i);
    return -1;
}

bool speak(Cpu &c, std::uint32_t player, std::uint32_t line) {
    if (!speaks_as_officer(player) || line >= voices().each || ld32(kStoryOnly)) return false;
    const int who = commander(player);
    if (who < 0) return std::fprintf(stderr, "[officers] player %u is no commander here\n", player + 1), false;
    std::uint32_t at = ld32(kNextEvent) & 31, free = 32;
    for (std::uint32_t i = 0; i < 32 && free == 32; ++i, at = (at + 1) & 31)
        if (ld32(kEvents + at * 4) == kNothing) free = at;
    if (free == 32) return false;
    const std::uint32_t side = ld8(player_at(player) + kPlayerSide) & 1;
    st32(kEvents + free * 4, kSpeaks | (line + 1) << 8 | static_cast<std::uint32_t>(who) << 16 | side << 24);
    st32(kNextEvent, (free + 1) & 31);
    Guest g(c);
    g.arg(0, free), g.arg(1, 1), g.arg(2, 1), g.arg(3, 4);
    g.call(kAnnounce);
    return true;
}

}  // namespace

std::uint32_t speaks(Cpu &c) {  // 0x19D520: a0 the event; the messages go to 0x4FDDE0, and v0 is how many
    const std::uint32_t event = ld32(c.r[4].w[0]), line = event >> 8 & 0xFF, who = event >> 16 & 0xFF, side = event >> 24;
    if (!line) return 0;
    st32(kMessages, kCommanderSpeaks | side << 6 | line << 8 | who << 16);
    set(c.r[2], 1);
    return c.r[31].w[0] | kReturn;
}

std::uint32_t line_next(Cpu &c) {  // 0x1A2490: a0 the message
    g_line = ld8(c.r[4].w[0] + 1);
    return 0;
}

std::uint32_t line_text(Cpu &c) {  // 0x1AC910: a0 where the text goes, a1 the voice
    const std::uint32_t voice = c.r[5].w[0] - kFirstVoice, line = g_line - 1;
    if (voice >= voices().voices || line >= voices().each) return 0;
    const std::uint32_t number = voice * voices().each + line;
    const std::string text = voices().lines[number].text + "@" + std::to_string(kFirstLine + number);
    for (std::uint32_t i = 0; i <= text.size(); ++i) st8(kText + i, static_cast<std::uint8_t>(text.c_str()[i]));
    set(c.r[5], kText), set(c.r[6], 0);
    return ENTER(0x1FD490);
}

// ---------------------------------------------------------------- when he speaks

namespace {

// Empires' remarks, in the order they have on its disc
enum Remark : std::uint32_t { kAdvantage = 0, kEven = 1, kDisadvantage = 2, kStrongholdTaken = 3, kSendHelp = 4, kMightRetreat = 7, kOnOurWay = 8, kCounterattack = 13,
    kRegret = 19, kEmptyWords = 20, kLastStand = 24, kNotOverYet = 26, kNothingStopsUs = 27, kFollowMe = 28, kCall = 32 };

// What has been said in this battle, in our own memory, so that a saved state has it too
constexpr std::uint32_t kMoves = kTold, kSaid = kTold + 4, kMood = kTold + 8, kMoodFor = kTold + 12, kLastSaid = kTold + 16, kAnswer = kTold + 20, kAnswerAt = kTold + 24, kMoodSince = kTold + 28;

constexpr std::uint32_t kLife = 0x1DE, kFullLife = 0x1DC;  // of a person: what is left in sixteenths of a point, and all of it in points
std::uint32_t person(std::uint32_t player) { return ld32(here().characters) + player * here().character_size; }

int morale(std::uint32_t side) {  // on average, of those who are there
    int sum = 0, count = 0;
    for (std::uint32_t k = 0; k < 10; ++k)
        if (const int m = static_cast<std::int16_t>(ld16(here().morale + side * here().morale_side + k * here().morale_commander)); m > 0) sum += m, ++count;
    return count ? sum / count : 0;
}

}  // namespace

void battle_begins() {
    for (std::uint32_t at = kMoves; at <= kMoodSince; at += 4) st32(at, 0);
}

// DW4_SPEAK=<frame>:<line>[,<frame>:<line>...] makes the first player say these lines, for tests
void battle_goes_on(Cpu &c) {
    static const char *test = std::getenv("DW4_SPEAK");
    for (const char *p = test; p && *p;) {
        char *end = nullptr;
        const std::uint64_t frame = std::strtoull(p, &end, 10);
        const std::uint32_t line = *end == ':' ? static_cast<std::uint32_t>(std::strtoul(end + 1, &end, 10)) : 0;
        if (frame == frame_count()) std::fprintf(stderr, "[officers] line %u at frame %llu: %s\n", line, static_cast<unsigned long long>(frame), speak(c, 0, line) ? "said" : "not said");
        p = *end == ',' ? end + 1 : "";
    }

    if ((!speaks_as_officer(0) && !speaks_as_officer(1)) || !voices().each) return;
    const std::uint32_t now = ld32(kMoves) + 1;  // the updates of this battle, 60 a second
    st32(kMoves, now);

    // Both may be officers: what concerns the army is said by the first of them, what concerns a man by himself
    const std::uint32_t first = speaks_as_officer(0) ? 0 : 1;
    const auto say = [&](std::uint32_t player, std::uint32_t line) {
        if (!speak(c, player, line)) return false;
        st32(kLastSaid, now);
        return true;
    };
    const auto once = [&](std::uint32_t player, std::uint32_t line, std::uint32_t bit) {
        if (ld32(kSaid) >> bit & 1) return;
        if (say(player, line)) st32(kSaid, ld32(kSaid) | 1u << bit);
    };
    if (now >= 60 && now < 60 * 60) once(first, kCall, 0);
    if (const std::uint32_t answer = ld32(kAnswer); answer && now >= ld32(kAnswerAt)) {
        st32(kAnswer, 0);
        say(answer >> 8, (answer & 0xFF) - 1);
    }

    const bool quiet = now - ld32(kLastSaid) >= 20 * 60;
    for (std::uint32_t player = 0; player < 2; ++player) {
        if (!speaks_as_officer(player)) continue;
        const int life = static_cast<std::int16_t>(ld16(person(player) + kLife)), full = static_cast<std::int16_t>(ld16(person(player) + kFullLife)) * 16;
        if (life <= 0 || full <= 0 || now < 120) continue;
        const std::uint32_t bits = 1 + player * 3;
        if (life * 5 < full) once(player, kLastStand, bits);
        else if (life * 5 < full * 2 && quiet) once(player, kSendHelp, bits + 1);
        else if (life * 5 > full * 3 && (ld32(kSaid) >> bits & 1) && quiet) once(player, kNotOverYet, bits + 2);
    }

    // How the battle stands, by the morale of both sides: when it has changed and stayed so for ten seconds, and not in the first minute
    const int ours = morale(ld8(player_at(first) + kPlayerSide) & 1), theirs = morale(~ld8(player_at(first) + kPlayerSide) & 1);
    if (now % 60 == 0 && now >= 60 * 60 && ours && theirs) {
        const std::uint32_t mood = ours * 2 > theirs * 3 ? 1 : theirs * 2 > ours * 3 ? 3 : 2;
        if (mood != ld32(kMood)) {
            const std::uint32_t since = (ld32(kMoodFor) >> 8 == mood ? ld32(kMoodFor) & 0xFF : 0) + 1;
            st32(kMoodFor, mood << 8 | since);
            if (since >= 10 && now - ld32(kLastSaid) >= 45 * 60 && say(first, mood == 1 ? kAdvantage : mood == 3 ? kDisadvantage : ld32(kMood) == 3 ? kCounterattack : kEven)) st32(kMood, mood), st32(kMoodSince, now);
        } else {
            st32(kMoodFor, 0);
            if (mood != 2 && now - ld32(kMoodSince) >= 180 * 60 && now - ld32(kLastSaid) >= 45 * 60) once(first, mood == 1 ? kFollowMe : kMightRetreat, mood == 1 ? 7 : 8);  // it has been so for three minutes
        }
    }
}

// Every event, before the game makes messages of it: what is said to it follows when the event has been shown. DW4_EVENTS=1 prints them
std::uint32_t event_next(Cpu &c) {  // 0x19D0C0: a0 its place in the ring
    static const bool log = std::getenv("DW4_EVENTS") != nullptr;
    const std::uint32_t event = ld32(kEvents + c.r[4].w[0] * 4);
    if (log) std::fprintf(stderr, "[event] frame %llu: %u, %u %u %u\n", static_cast<unsigned long long>(frame_count()), event & 0xFF, event >> 8 & 0xFF, event >> 16 & 0xFF, event >> 24);
    if (event == kNothing || !voices().each) return 0;
    enum : std::uint32_t { kSealed = 3, kManyDefeated = 10, kMoraleDrops = 15, kChallenged = 18 };
    const std::uint32_t kind = event & 0xFF, a = event >> 8 & 0xFF, b = event >> 16 & 0xFF, d = event >> 24, now = ld32(kMoves);
    if (kind != kSealed && kind != kManyDefeated && kind != kMoraleDrops && kind != kChallenged) return 0;
    const auto answer = [&](std::uint32_t player, std::uint32_t line, std::uint32_t quiet) {  // after so many seconds without a word of his
        if (now - ld32(kLastSaid) >= quiet * 60) st32(kAnswer, (line + 1) | player << 8), st32(kAnswerAt, now + 30);
    };
    bool said = false;
    for (std::uint32_t player = 0; player < 2 && !said; ++player) {
        if (!speaks_as_officer(player)) continue;
        const std::uint32_t side = ld8(player_at(player) + kPlayerSide) & 1, voice = ld8(record_at(ld16(player_at(player) + kPlayerRecord)) + kRecordVoice);
        const std::uint32_t who = static_cast<std::uint32_t>(commander(player));
        said = true;
        if (kind == kSealed && a == side && b == who) answer(player, kStrongholdTaken, 5);
        else if (kind == kSealed && a != side) answer(player, kCounterattack, 30);
        else if (kind == kManyDefeated && a == who && d == side && b && b % 100 == 0) answer(player, voice < 48 ? kNothingStopsUs : kFollowMe, 5);  // two of the voices thank a friend there
        else if (kind == kMoraleDrops && a == side && b != who && !d) answer(player, kOnOurWay, 60);
        else if (kind == kChallenged && a == player) answer(player, now & 1 ? kRegret : kEmptyWords, 10);
        else said = false;
    }
    return 0;
}

}  // namespace dw4ce::officers
