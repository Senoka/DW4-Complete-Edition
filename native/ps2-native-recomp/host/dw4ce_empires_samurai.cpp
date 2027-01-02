// The 19 characters of Samurai Warriors as officers of Empires.
//
// What they are in a battle is in dw4ce_dw5.cpp, for both games. Here is what only Empires has: it counts its officers from 0 to 279, 280 stands for nobody, and behind that it has room for records
// nobody uses; there they are, as the officers 281 to 299 (dw5::kEmpiresRecord).
//
// Without the disc of Samurai Warriors, or with samurai = 0, none of this happens.

#include "dw4ce_empires_samurai.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_swguards.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_empires.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/disc.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#define ENTER(address) address##u

namespace dw4ce::samurai {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u, kRecords = 0x3C80F4, kRecordSize = 26, kRecordBody = 4, kFirstPlayer = 0x21F, kOfficers = 0x118;
constexpr std::uint32_t kModeOfGame = 0x4D7F64, kCampaign = 4, kVersus = 5;

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t ask(Cpu &c, std::uint32_t routine, std::uint32_t a = 0, std::uint32_t b = 0) {
    Guest g(c);
    g.arg(0, a), g.arg(1, b);
    return g.call(routine);
}
// Which of the 19 a record is of, 19: none
std::uint32_t which_is(std::uint32_t record) {
    const std::uint32_t k = dw5::is(record) ? ld8(ld32(kRecords) + record * kRecordSize + kRecordBody) - dw5::kFirstBody : dw5::kOfSw1;
    return k < dw5::kOfSw1 ? k : dw5::kOfSw1;
}

// Everybody who leads a squad, on both sides: (side, number, record, whether he is the second one of a squad)
template <class F> void leaders(Cpu &c, F &&f) {
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0, n = ask(c, 0x1407A0, side) & 0xFF; i < n; ++i) {
            if (!(ask(c, 0x13FD60, side, i) & 0xFF)) continue;
            f(side, i, ask(c, 0x140580, side, i), false);
            if (ask(c, 0x140380, side, i) & 0xFF) f(side, i, ask(c, 0x1404A0, side, i), true);
        }
}

// For tests: DW4_GUEST=<0 to 18, 19 to 22 the created officers>[,<...>]: the first player is this one, and the next commanders are the next ones. A number that is none leaves one out
void put_into_battle(Cpu &c, const char *s) {
    constexpr std::uint32_t kAll = dw5::kOfSw1 + 4;
    const auto record_of = [](std::uint32_t k) { return k < dw5::kOfSw1 ? dw5::kEmpiresRecord + k : 42 + k - dw5::kOfSw1; };
    std::uint32_t n = 0;
    const auto next = [&]() -> std::uint32_t {
        if (!*s) return kAll;
        char *end = nullptr;
        const std::uint32_t k = static_cast<std::uint32_t>(std::strtoul(s, &end, 10));
        s = *end ? end + 1 : end;
        return k;
    };
    if (const std::uint32_t k = next(), all = ld32(kRecords); k < kAll) {
        for (std::uint32_t i = 0; i < kRecordSize; ++i) st8(all + kFirstPlayer * kRecordSize + i, ld8(all + record_of(k) * kRecordSize + i));
        ++n;
    }
    leaders(c, [&](std::uint32_t side, std::uint32_t i, std::uint32_t record, bool second) {
        if (record >= kOfficers || second || !*s) return;
        const std::uint32_t k = next(), at = ld32(0x3C8100 + side * 4) + ld8(ld32(0x3C8110 + side * 4) + i * 0x10) * 12 + 2;
        if (k < kAll) st16(at, static_cast<std::uint16_t>(record_of(k))), ++n;
    });
    std::fprintf(stderr, "[samurai] test: %u of them put into the battle\n", n);
}

}  // namespace

void tables(std::uint32_t styles, std::uint32_t bodies) { empires::guest_tables(styles, bodies, styles ? dw5::kEmpiresRecord + dw5::kOfSw1 - kOfficers : 0); }

std::uint32_t look_of(Cpu &c, std::uint32_t player) { return ld32(kModeOfGame) == kVersus ? ask(c, 0x316970, player) : 0; }

// A commander's weapon is the one he was equipped with for the battle; in Versus Mode everybody has the same level
std::uint32_t weapon_level(Cpu &c, std::uint32_t which) {
    static const char *level = std::getenv("DW4_DW5_LEVEL");  // for tests, 0 to 10
    if (level) return static_cast<std::uint32_t>(std::atoi(level)) % 11;
    if (ld32(kModeOfGame) != kCampaign) return 6;
    std::uint32_t is = 0;
    leaders(c, [&](std::uint32_t side, std::uint32_t i, std::uint32_t record, bool) {
        if (dw5::carried_by(record) != which) return;
        const std::uint32_t commander = ld8(here().squads + side * 0x6798 + i * kSquadSize + 0x55);
        if ((ask(c, 0x143DE0, side, commander) & 0xFF) == i) is = ask(c, 0x1437E0, side, commander) % 11;
    });
    return is;
}

static void battle(Cpu &c) {
    if (!dw5::on()) return dw5::cast(c, {});
    static const char *test = std::getenv("DW4_GUEST");
    if (test && *test) put_into_battle(c, test);
    static const char *pair = std::getenv("DW4_PAIR");  // another: the first player in VS MODE is this one, the second the next one in the second costume
    if (const std::uint32_t k = pair ? static_cast<std::uint32_t>(std::atoi(pair)) : dw5::kOfSw1, chosen = ld32(0x3C8B34); k < dw5::kOfSw1 && chosen && ld32(kModeOfGame) == kVersus) {
        for (std::uint32_t i = 0; i < 2 * kRecordSize; ++i) st8(ld32(kRecords) + kFirstPlayer * kRecordSize + i, ld8(ld32(kRecords) + (dw5::kEmpiresRecord + (k + i / kRecordSize) % dw5::kOfSw1) * kRecordSize + i % kRecordSize));
        st32(chosen + 8, 0), st32(chosen + 12, 2);
    }
    std::vector<std::uint32_t> men;
    leaders(c, [&](std::uint32_t, std::uint32_t, std::uint32_t record, bool) {
        if (const std::uint32_t k = which_is(record); k < dw5::kOfSw1) men.push_back(k);
    });
    // The created officers the computer plays. What goes by its own rules has one place for each of the 19, so a second one with the same weapon has a plain one in this battle
    for (std::uint32_t i = 0; i < 4; ++i) edited::arm_in_empires(i, true);
    leaders(c, [&](std::uint32_t, std::uint32_t, std::uint32_t record, bool) {
        const std::uint32_t k = record - 42 < 4 ? dw5::carried_by(record) : dw5::kOfSw1;
        if (k == dw5::kOfSw1) return;
        const bool twice = std::find(men.begin(), men.end(), k) != men.end();
        std::fprintf(stderr, "[samurai] created officer %u has the weapon of number %u%s\n", record - 41, k, twice ? ", but somebody else here has it: a plain one" : "");
        twice ? edited::arm_in_empires(record - 42, false) : men.push_back(k);
    });
    dw5::cast(c, men);
}

// 0x1CA3A0: a battle is set up, and the game is about to list which bodies and moves it needs
std::uint32_t battle_begins(Cpu &c) {
    static bool inside = false;  // (unique::battle asks the game itself)
    if (inside) return unique::battle(c);
    inside = true;
    battle(c);
    const std::uint32_t to = unique::battle(c);
    return inside = false, to;
}

// 0x130460, 0x130C80: a file of the disc is asked for by its number (a0)
std::uint32_t file_wanted(Cpu &c) {
    if (std::uint32_t number = c.r[4].w[0] & 0xFFFF; dw5::file(number) || swguards::file(number)) set(c.r[4], number);
    return empires_editor::reads_now(c);
}

// 0x144100: the name a1, in the program's other language or not (a0); 0x144160 is dw5::name_asked
std::uint32_t name_asked(Cpu &c) {
    const std::uint32_t text = dw5::name_text(c.r[5].w[0]);
    if (!text) return 0;
    set(c.r[2], text);
    return c.r[31].w[0] | kReturn;
}

// 0x13CEB0: to which of the three classes a kind of weapon (a0) belongs, whose level a force raises. The game has them for its own 47 kinds; each of theirs is in the one of the character he is
// made after
std::uint32_t weapon_class(Cpu &c) {
    const std::uint32_t k = c.r[4].w[0] - dw5::kFirstKind;
    if (k < dw5::kOfSw1 && dw5::on()) set(c.r[4], dw5::made_after(k));
    return 0;
}


// The file the setup makes for Empires, and where it lies (below, with the pictures)
namespace {
constexpr std::uint32_t kPicturesOnDisc = 0xFC0000, kLeadings = 37, kOccasions = kLeadings + 23;
std::vector<std::uint8_t> g_leading;  // for each of the 19 and each occasion (leading an army, then on the map): sector, size, where the text is
void pictures();
}  // namespace

// ---------------------------------------------------------------- what they say
//
// Empires asks for a text by the voice of an officer, and only 59 voices have texts. The 19 have the voice of the created man or woman in their records; what they say of their own is put in the place
// of that here, when one of them is the one who speaks. Where they have nothing that fits, the other's text and voice stay.
namespace {
constexpr std::uint32_t kSaysHere = dw5::kOfEmpires + 0x1F000, kReady = 26, kNone = 255, kLeading = 0x5B000000;  // (from this number on a recording is one of g_leading)
std::uint32_t g_asked = 0xFFFF, g_face = 0xFFFF;  // whose voice and whose face was asked for last
// Empires' 37 occasions of leading an army, and which of their lines says the same
constexpr std::uint8_t kLeads[37] = {3, 0, 4, 3, 7, 7, 4, 4, 26, kNone, kNone, kNone, kNone, 3, kNone, kNone, kNone, 4, 2, 33, 33, kNone, 3, 2, 26, 4, 6, kNone, 26, kNone, 33, kNone, kNone, kNone, 3, kNone, kNone};
std::uint32_t says(Cpu &c, std::uint32_t record, std::uint32_t n, std::uint32_t way) {
    const std::uint32_t k = which_is(record);
    if (k >= dw5::kOfSw1 || n == kNone || !dw5::sentence(k, n, kSaysHere)) return 0;
    set(c.r[5], kSaysHere), set(c.r[6], 0), set(c.r[7], way), set(c.r[8], 2);
    return ENTER(0x1FB800);  // the text goes to a0, its two first marks say where it is shown
}
}  // namespace
namespace {
// Who of them sounds like the created man or woman whose voice stands in where Samurai Warriors has nothing: compared by pitch and spectrum (0, 1, 4, 5 the man, 6, 7, 8, 18 the woman). The others say
// such a thing without a voice: the text is there, and nobody speaks with a wrong one
constexpr std::uint32_t kSoundsAlike = 1u << 0 | 1u << 1 | 1u << 4 | 1u << 5 | 1u << 6 | 1u << 7 | 1u << 8 | 1u << 18, kNoRecording = 0xFFFFFFFF, kNoneInScene = 0x80000000;
bool alike(std::uint32_t k) { return kSoundsAlike >> k & 1; }
// A text with the number and the size of its recording behind it, as the game has them
void put_text(std::uint32_t at, const std::string &text, std::uint32_t number, std::uint32_t size) {
    const std::uint32_t words = (at + static_cast<std::uint32_t>(text.size()) + 4) & ~3u;
    std::memcpy(g_ram + at, text.c_str(), text.size() + 1);
    st32(words, number), st32(words + 4, size);
}
// Silence, in sixteen lengths of a quarter of a second each, made when the file is read (pictures()). The game waits for the end of a sentence at some places (SELECT PROPOSAL, 0x3323C0), so there has to be one
constexpr std::uint32_t kSilence = 0x5C000000, kSilences = 16, kQuarter = 197, kFrame = 16;  // (197 times 28 samples, 22,050 of them a second)
std::array<std::uint32_t, kSilences> g_silent{};
std::uint32_t silent_size(std::uint32_t which) { return kFrame * ((which + 1) * kQuarter + 3); }
struct Silence { std::uint32_t number, size; };
Silence silence_as_long_as(std::uint32_t text) {  // as the recording that stands behind a text of the game
    const std::uint32_t words = (text + static_cast<std::uint32_t>(std::strlen(reinterpret_cast<const char *>(g_ram + text))) + 4) & ~3u, which = std::min(ld32(words + 4) / (kFrame * kQuarter), kSilences - 1);
    return {kSilence + which, silent_size(which)};
}
struct Own { std::uint32_t sector = 0, size = 0, text = 0; };
Own own_line(std::uint32_t k, std::uint32_t occasion) {
    pictures();
    Own o;
    if (!g_leading.empty() && occasion < kOccasions) std::memcpy(&o, g_leading.data() + (k * kOccasions + occasion) * 12, 12);
    return o.size && o.text < g_leading.size() ? o : Own{};
}
std::string words_of(const Own &o) { return reinterpret_cast<const char *>(g_leading.data() + o.text); }
}  // namespace
std::uint32_t voice_asked(Cpu &c) { return g_asked = c.r[4].w[0], 0; }                     // 0x13E7D0
std::uint32_t face_asked(Cpu &c) { return g_face = c.r[4].w[0], looks::face_asked(c); }  // 0x14F220
// 0x1AA4F0: a1 the voice, a2 the occasion, a3 whose side. Each of them has lines of his own for these, from the stages of Samurai Warriors (build_sw1.py). What stands around the words, where they are
// shown and in which colour the name is, comes from the text of the game that is asked for (0x5799F0, a list for each voice of the battle, 0x556700)
std::uint32_t says_leading(Cpu &c) {
    constexpr std::uint32_t kVoicesHere = 0x556700, kTexts = 0x5799F0;
    const std::uint32_t k = which_is(g_asked), n = c.r[6].w[0], voice = c.r[5].w[0];
    if (k >= dw5::kOfSw1 || n >= kLeadings) return 0;
    const Own mine = own_line(k, n);
    std::uint32_t list = 0;
    while (list < 16 && ld8(kVoicesHere + list) != voice) ++list;
    if (list == 16 && mine.size) list = 0;  // (the list is full, or she came later: from the text only what stands around the words is taken, and that is the same for every voice)
    if (list < 16 && (mine.size || (kLeads[n] == kNone && !alike(k)))) {
        const std::uint32_t theirs = ld32(ld32(kTexts + list * 4) + n * 4);
        std::string text;
        for (std::uint32_t i = 0; i < 64 && ld8(theirs + i) && ld8(theirs + i) != '"'; ++i) text += static_cast<char>(ld8(theirs + i));
        if (mine.size) text += '"' + words_of(mine) + '"';
        else text = reinterpret_cast<const char *>(g_ram + theirs);
        if (!text.empty() && text.size() < 240) {
            const Silence nobody = silence_as_long_as(theirs);
            put_text(kSaysHere, text, mine.size ? kLeading + k * kOccasions + n : nobody.number, mine.size ? mine.size : nobody.size);
            return set(c.r[5], kSaysHere), set(c.r[6], 0), set(c.r[8], 2), ENTER(0x1FB800);
        }
    }
    return says(c, g_asked, kLeads[n], c.r[7].w[0]);
}
std::uint32_t says_ready(Cpu &c) { return says(c, g_asked, kReady, 2); }                    // 0x1AA590
// 0x1AA830, 0x1AA700, 0x1AA5D0: a2 the occasion, a3 the voice of the one he speaks to. Three lists, as in XL
std::uint32_t says_first(Cpu &c) { return says(c, g_face, c.r[6].w[0] < 19 ? c.r[6].w[0] : kNone, 2); }
std::uint32_t says_second(Cpu &c) { return says(c, g_face, c.r[6].w[0] < 14 ? 19 + c.r[6].w[0] : kNone, 2); }
std::uint32_t says_third(Cpu &c) { return says(c, g_face, c.r[6].w[0] < 14 ? 33 + c.r[6].w[0] : kNone, 2); }
// 0x16EFA0, 0x16EE10: a0 the kind of recording (1 a player's cries, 6 what is said), a1 which
std::uint32_t cries(Cpu &c, std::uint32_t part) {
    const std::uint32_t k = which_is(g_asked);
    return c.r[4].w[0] == 1 && k < dw5::kOfSw1 && c.r[5].w[0] == ld8(ld32(kRecords) + g_asked * kRecordSize + 3) ? dw5::cries_of(c, k, part) : 0;
}
std::uint32_t cries_head(Cpu &c) { return cries(c, 0); }
std::uint32_t recorded(Cpu &c) {
    const std::uint32_t i = c.r[5].w[0] - kLeading, to = c.r[6].w[0];
    if (c.r[4].w[0] != 6) return cries(c, 1);
    if (const std::uint32_t which = c.r[5].w[0] - kSilence; which < kSilences && g_silent[which]) return st32(to, kPicturesOnDisc), st32(to + 4, g_silent[which]), st32(to + 8, silent_size(which)), c.r[31].w[0] | kReturn;
    if (i >= dw5::kOfSw1 * kOccasions || g_leading.empty()) return dw5::spoken(c, c.r[5].w[0]);
    std::array<std::uint32_t, 3> mine;
    std::memcpy(mine.data(), g_leading.data() + i * 12, 12);
    st32(to, kPicturesOnDisc), st32(to + 4, mine[0]), st32(to + 8, mine[1]);
    if (std::getenv("DW4_DW5_LOG")) std::fprintf(stderr, "[voice] %llu: line %u of number %u, %u bytes\n", static_cast<unsigned long long>(frame_count()), i % kOccasions, i / kOccasions, mine[1]);
    return c.r[31].w[0] | kReturn;
}

// On the map: 0x344270, a0 one of 23 occasions, a1 the voice, a2 and a3 where the number and the size of the recording go; v0 the text. Two of them follow one another for one talk
std::uint32_t says_on_map(Cpu &c) {
    constexpr std::uint32_t kAllTexts = 0x3C8B88, kVoices = 59, kJoins = 7;
    const std::uint32_t k = which_is(g_asked), n = c.r[4].w[0], room = kSaysHere + 0x200 + (n & 1) * 0x100;
    if (k >= dw5::kOfSw1 || n >= kOccasions - kLeadings) return 0;
    const Own mine = own_line(k, kLeadings + n);
    const bool after = n == kJoins + 1 && own_line(k, kLeadings + kJoins).size;  // what he says when he joins is one sentence, not two
    if (!mine.size && !after && alike(k)) return 0;
    std::uint32_t text = room;
    if (mine.size || after) put_text(room, mine.size ? words_of(mine) : std::string{}, kNoRecording, 0);
    else text = ld32(ld32(kAllTexts) + 4 + (n * kVoices + c.r[5].w[0]) * 4);
    const Silence nobody = after || mine.size || !ld8(text) ? Silence{kNoRecording, 0} : silence_as_long_as(text);
    st32(c.r[6].w[0], mine.size ? kLeading + k * kOccasions + kLeadings + n : nobody.number), st32(c.r[7].w[0], mine.size ? mine.size : nobody.size);
    return set(c.r[2], text), c.r[31].w[0] | kReturn;
}
// 0x326FD0: in an event on the map somebody begins to speak (a0 the command, the two people at 0x6A37A4); the text comes by another command
std::uint32_t heard_on_map(Cpu &c) {
    const std::uint32_t k = which_is(ld32(ld16(c.r[4].w[0] + 4) ? 0x6A37A8 : 0x6A37A4));
    return k < dw5::kOfSw1 && !alike(k) ? set(c.r[2], c.r[4].w[0] + 0x20), c.r[31].w[0] | kReturn : 0;
}
// In scenes of the story they have no voice at all, only the text and the movement (the owner's wish). 0x2050C0, 0x205170: the recording of the next one who speaks, to a1 and a2, is asked for ahead;
// 0x207CBC, 0x207DDC: somebody speaks now, s3 the number
std::uint32_t scene_voice(Cpu &c, std::uint32_t speaker) {
    if (!dw5::on() || which_is(speaker) >= dw5::kOfSw1) return 0;
    st32(c.r[5].w[0], kNoneInScene), st32(c.r[6].w[0], kNoneInScene);
    return c.r[31].w[0] | kReturn;
}
std::uint32_t scene_speaks_next(Cpu &c) { return dw5::on() ? scene_voice(c, ask(c, 0x2DAC60, ld16(c.r[4].w[0] + 4))) : 0; }
std::uint32_t scene_player_next(Cpu &c) { return dw5::on() ? (ask(c, 0x209E10), scene_voice(c, g_asked)) : 0; }
// The text goes when nothing is heard any more and it has stood for 60 steps at least (0x24EFE0, 0x5FE024 counts them). Without a voice it would be gone after a second, however long it is: so it
// stays for as long as the recording that belongs to it would have lasted (s2 its size: 16 bytes are 28 samples, 22,050 of them a second)
namespace {
std::uint32_t g_text_stays = 0;
}
std::uint32_t scene_speaks(Cpu &c) {
    g_text_stays = 0;
    if (which_is(g_asked) >= dw5::kOfSw1) return 0;
    if (c.r[19].w[0] != kNoneInScene && c.r[18].w[0] < 0x100000) g_text_stays = static_cast<std::uint32_t>(c.r[18].w[0] / 16.0f * 28 / 22050 * 60);
    return set(c.r[19], kNoneInScene), 0;
}
std::uint32_t scene_text(Cpu &) {  // 0x24EFE0, once a step
    constexpr std::uint32_t kStood = 0x5FE024, kLeast = 59;
    const std::uint32_t n = ld32(kStood);
    if (!g_text_stays || n == 0xFFFFFFFF) return 0;
    if (--g_text_stays && n >= kLeast) st32(kStood, kLeast - 1);
    return 0;
}
// A test: DW4_SAY=<picture>:<how many pictures between>:<side>:<squad>:<first>: that officer says one line after another of the 37. 0x1785F0 looks for messages once a picture; before it does, the
// routine for such a line runs (0x19F6A0: occasion, side and squad in one word) and comes back to it. Not as a Guest: one that has to wait for the sound is broken off, and the next one waits for ever
std::uint32_t says_test(Cpu &c) {
    static const char *spec = std::getenv("DW4_SAY");
    static std::uint32_t back = 0;
    static unsigned long long last = 0;
    if (!spec) return 0;
    if (back) return c.r[31].sd[0] = static_cast<std::int32_t>(std::exchange(back, 0u)), 0;
    unsigned long long at = 0;
    unsigned every = 0, side = 0, squad = 0, first = 0;
    if (std::sscanf(spec, "%llu:%u:%u:%u:%u", &at, &every, &side, &squad, &first) != 5 || !every || frame_count() < at || frame_count() == last || (frame_count() - at) % every) return 0;
    const std::uint32_t n = first + static_cast<std::uint32_t>((frame_count() - at) / every), word = kSaysHere + 0x3E0;
    if (n >= kLeadings) return 0;
    last = frame_count(), back = c.r[31].w[0];
    st32(word, side << 6 | n << 10 | squad << 16);
    std::fprintf(stderr, "[say] %llu: occasion %u\n", last, n);
    set(c.r[4], word), c.r[31].sd[0] = 0x1785F0;
    return ENTER(0x19F6A0);
}
// Before a duel: 0x2231D0 tells which text it is (two for each voice: he challenges, he accepts), 0x2D8450 gets it (a0). Their own, as in XL
namespace {
bool g_duel = false;
}
std::uint32_t duel_asked(Cpu &) { return g_duel = true, 0; }
std::uint32_t duel_said(Cpu &c) {
    constexpr std::uint32_t kChallenges = 33, kAccepts = 47;
    const std::uint32_t k = std::exchange(g_duel, false) ? which_is(g_asked) : dw5::kOfSw1;
    if (k >= dw5::kOfSw1) return 0;
    const std::uint32_t n = c.r[4].w[0] - ld8(ld32(kRecords) + g_asked * kRecordSize + 3) * 2, room = kSaysHere + 0x100 + (n & 1) * 0x80;
    if (n > 1 || !dw5::sentence(k, n ? kAccepts : kChallenges, kSaysHere + 0x300)) return 0;
    std::string text = reinterpret_cast<const char *>(g_ram + kSaysHere + 0x300);
    const std::uint32_t words = (kSaysHere + 0x300 + static_cast<std::uint32_t>(text.size()) + 4) & ~3u, number = ld32(words), size = ld32(words + 4);
    if (const std::size_t from = text.find('"'); from != std::string::npos && !n) text = text.substr(from + 1, text.rfind('"') - from - 1);  // (the one of a battle has his name before it)
    if (text.size() > 100) return 0;
    put_text(room, text, number, size);
    return set(c.r[2], room), c.r[31].w[0] | kReturn;
}

// ---------------------------------------------------------------- scenes of the story
//
// They have everything in packs, one for each character (0x7A8 on) and one for each body of the others, and ask for the files in them by number (0x2DEEA0). Of ours there are none: each file is put
// into the memory when it is asked for, and given back with the packs (0x2DEBF0).
namespace {
constexpr std::uint32_t kPieces = dw5::kOfEmpires + 0x1F400, kMostPieces = 126, kInScene = 0x69F170, kMostInScene = 15, kWeaponsOfScene = 0x69F1B0;  // the records of those who are in it, the models of their weapons
}
std::uint32_t scene_file(Cpu &c) {  // 0x2DEEA0: a0 the number
    if (std::uint32_t number = c.r[4].w[0] & 0xFFFF; !dw5::file(number)) return 0;
    const std::uint32_t at = dw5::file_now(c.r[4].w[0] & 0xFFFF), n = ld32(kPieces);
    if (at && n < kMostPieces) st32(kPieces + 4 + n * 4, at), st32(kPieces, n + 1);
    set(c.r[2], at);
    return c.r[31].w[0] | kReturn;
}
std::uint32_t scene_over(Cpu &) {  // 0x2DEBF0
    for (std::uint32_t i = 0, n = std::min(ld32(kPieces), kMostPieces); i < n; ++i) reserve::give(ld32(kPieces + 4 + i * 4));
    st32(kPieces, 0);
    return 0;
}
std::uint32_t scene_armed(Cpu &c) {  // 0x1C7610: the models a0 are asked for
    if (c.r[4].w[0] != kWeaponsOfScene || !dw5::on()) return 0;
    std::vector<std::uint32_t> men;
    for (std::uint32_t i = 0; i < kMostInScene; ++i)
        if (const std::uint32_t record = ld32(kInScene + i * 4), k = record < 0x400 ? which_is(record) : dw5::kOfSw1; k < dw5::kOfSw1) men.push_back(k);
    dw5::cast(c, men);
    if (!men.empty()) dw5::scene_weapons(c);
    return 0;
}

// ---------------------------------------------------------------- pictures
//
// Portraits are in dw4ce_dw5.cpp, for both games. Empires has two more of an officer, beside his life bar (archive 0x15, 3 sectors each) and when he speaks on the map (archive 0xF, 25): theirs are in
// a file of their own, sw1_emp.bin (mods/build_sw1.py), which lies on a part of the disc that does not exist; and the painting of the results is the one XL has.
namespace {

constexpr std::uint32_t kFiles = 0x4B9AA0, kBar = 0x15, kTalker = 0xF, kBarSectors = 3, kPictureSectors = 28;
void pictures() {  // (without the file there is nothing to be seen in their places)
    [[maybe_unused]] static const bool there = [] {
        std::vector<std::uint8_t> file;
        if (std::FILE *in = os::open(g_options.game_dir + "/sw1_emp.bin", "rb")) {
            std::fseek(in, 0, SEEK_END), file.resize(static_cast<std::size_t>(std::ftell(in))), std::fseek(in, 0, SEEK_SET);
            if (std::fread(file.data(), 1, file.size(), in) != file.size()) file.clear();
            std::fclose(in);
        }
        const bool good = file.size() > (1 + dw5::kOfSw1 * kPictureSectors) * disc::kSector && !std::memcmp(file.data(), "SW1E\2", 5);
        if (!good) {
            std::fprintf(stderr, "[samurai] no sw1_emp.bin: they have no pictures beside the life bar and on the map\n");
            file.assign((1 + dw5::kOfSw1 * kPictureSectors) * disc::kSector, 0);
            for (std::uint32_t i = 0; i < dw5::kOfSw1 * 2; ++i) {
                const std::uint16_t size[2] = {i & 1 ? std::uint16_t{192} : std::uint16_t{56}, i & 1 ? std::uint16_t{256} : std::uint16_t{64}};
                const std::uint32_t dots = size[0] * size[1], head[12] = {0x324D4954, 0x00010004, 0, 0, 48 + dots + 1024, 1024, dots, 0x01000030, 0x05030100, size[0] | std::uint32_t{size[1]} << 16};
                std::memcpy(file.data() + (1 + i / 2 * kPictureSectors + (i & 1) * kBarSectors) * disc::kSector, head, sizeof head);
            }
        }
        if (good) {  // what they say when they lead an army: a table of recordings, and the texts
            const auto at = [&](std::uint32_t n) { std::uint32_t v; return std::memcpy(&v, file.data() + n * 4, 4), v; };
            const std::size_t from = std::size_t{at(3)} * disc::kSector, size = std::size_t{at(4)} * disc::kSector;
            if (at(5) == kOccasions && from + size <= file.size() && size >= dw5::kOfSw1 * kOccasions * 12) g_leading.assign(file.begin() + static_cast<std::ptrdiff_t>(from), file.begin() + static_cast<std::ptrdiff_t>(from + size));
            if (!g_leading.empty()) g_leading.back() = 0;
        }
        for (std::uint32_t i = 0; i < kSilences; ++i) {  // 16 bytes of nothing, the sound, its end as in every recording
            g_silent[i] = static_cast<std::uint32_t>(file.size() / disc::kSector);
            std::vector<std::uint8_t> sound(silent_size(i));
            sound[sound.size() - 2 * kFrame + 1] = 1, sound[sound.size() - kFrame + 1] = 7, std::fill(sound.end() - kFrame + 2, sound.end(), std::uint8_t{0x77});
            sound.resize((sound.size() + disc::kSector - 1) / disc::kSector * disc::kSector);
            file.insert(file.end(), sound.begin(), sound.end());
        }
        disc::add_extra(kPicturesOnDisc, std::move(file));
        return good;
    }();
}
// Where a picture of this one begins, counted from the beginning of an archive of the game
std::uint32_t sector(std::uint32_t archive, std::uint32_t k, std::uint32_t from) { return kPicturesOnDisc + 1 + k * kPictureSectors + from - ld32(kFiles + archive * 8); }
std::uint32_t g_bar = dw5::kOfSw1;  // whose bar is being loaded

}  // namespace

// 0x14F2F0: the picture beside the life bar of the record a0 is wanted; 0x14F380: a1 is the first sector of it
std::uint32_t bar_wanted(Cpu &c) { return g_bar = which_is(c.r[4].w[0]), g_bar < dw5::kOfSw1 ? 0 : looks::bar_wanted(c); }
std::uint32_t bar_loaded(Cpu &c) {
    if (g_bar >= dw5::kOfSw1) return looks::bar_loaded(c);
    pictures(), set(c.r[5], sector(kBar, g_bar, 0));
    return 0;
}
// 0x1513C4, 0x1513D8: the picture of somebody (s3) who speaks is about to be loaded, a2 its first sector
std::uint32_t talker_loaded(Cpu &c) {
    const std::uint32_t k = which_is(c.r[19].w[0]);
    if (k >= dw5::kOfSw1) return looks::talker_loaded(c);
    pictures(), set(c.r[6], sector(kTalker, k, kBarSectors));
    return 0;
}

void talker_picture(std::uint32_t k, std::uint32_t at) { pictures(), disc::read(kPicturesOnDisc + 1 + k * kPictureSectors + kBarSectors, kPictureSectors - kBarSectors, g_ram + at); }
// 0x20BB10, 0x20BD80: an edited officer's painting of the results and on the map, a0 his record counted from 42, a1 where to, a2 whether the game waits for it
std::uint32_t large(Cpu &c, std::uint32_t archive, std::uint32_t first, std::uint32_t sectors) {
    const bool later = c.r[6].w[0] != 0;
    set(c.r[4], archive), set(c.r[6], first - ld32(kFiles + archive * 8)), set(c.r[7], sectors);
    return (later ? 0x1305A0u : 0x131010u) | kReturn;
}
std::uint32_t painting_edited(Cpu &c) {
    const std::uint32_t k = which_is(c.r[4].w[0] + 42);
    return k < dw5::kOfSw1 ? large(c, 0x11, dw5::painting_from(k), 55) : looks::painting_edited(c);
}
std::uint32_t talker_edited(Cpu &c) {
    const std::uint32_t k = which_is(c.r[4].w[0] + 42);
    if (k < dw5::kOfSw1) pictures();
    return k < dw5::kOfSw1 ? large(c, 0x10, kPicturesOnDisc + 1 + k * kPictureSectors + kBarSectors, kPictureSectors - kBarSectors) : looks::talker_edited(c);
}

// ---------------------------------------------------------------- a campaign
//
// Its officers stand in a table of 16 bytes each, in a block with the regions and the forces, and nearly everybody finds it through 0x6A1920. Here it lies in our memory, with room for 300; what
// comes behind it in the block is asked for apart (0x2EA840, 0x2EA850). Loops over all officers go on to the 300th (build_emp.py, Officers), and where the game asks whether a number is an officer's
// (below 280, which is nobody) the answer is corrected right behind (`officer`).
//
// Where they are: in the historic scenarios the game has 138 officers who serve nobody yet. Each of them turns up in one of the 24 regions, in a turn of his own, and is found there by whoever
// looks for people: the player or the others. Theirs are added to these, one in each of 19 regions, so nobody's army is changed. They lie to one another as they do in Japan, the lords with their
// own people next to them, two more every turn from the first on. In Fictional Mode, where the game throws everybody about, it does so with them too: they may lead a force there from the start.
// And they can be chosen as the ruler wherever a created officer can.
namespace {

constexpr std::uint32_t kTable = dw5::kOfEmpires, kOfficer = 16, kSaved = kOfficers * kOfficer, kKept = kTable + 0x12C0, kTail = dw5::kOfSw1 * kOfficer;
constexpr std::uint32_t kPlaces = dw5::kOfEmpires + 0x1E000, kPlaceRoom = 0x140;  // what of them belongs to each of the three saves, and to the one of now
constexpr std::uint32_t kFirstOfficers = kPlaces + 0x800, kFirstSize = 42 * kOfficer;  // the 42 characters as the disc has them
constexpr std::uint32_t kBlock = 0x6A1918, kTableAt = 0x6A1920, kInBlock = 0x4C0;
static_assert(kTable + (dw5::kEmpiresRecord + dw5::kOfSw1) * kOfficer <= kKept && kKept + kTail <= dw5::kOfEmpires + 0x1800 && kTail <= kPlaceRoom);
// of an officer
constexpr std::uint32_t kMerit = 4, kSoldiers = 6, kTurn = 11, kWhat = 12;
constexpr std::uint32_t kFree = 0, kHere = 1, kServes = 2, kNot = 4, kNobodys = 16, kGeneral = 1, kRuler = 4;
constexpr std::uint32_t state_of(std::uint32_t w) { return w >> 4 & 7; }
constexpr std::uint32_t force_of(std::uint32_t w) { return w >> 7 & 31; }
constexpr std::uint32_t rank_of(std::uint32_t w) { return w >> 20 & 7; }
constexpr std::uint32_t what(std::uint32_t kind, std::uint32_t state, std::uint32_t force, std::uint32_t region, std::uint32_t rank) { return (kind & 15) | state << 4 | force << 7 | region << 12 | rank << 20; }

constexpr std::uint32_t tail() { return kTable + dw5::kEmpiresRecord * kOfficer; }
void copy(std::uint32_t to, std::uint32_t from, std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; i += 4) st32(to + i, ld32(from + i));
}
bool moved() { return dw5::on() && ld32(kTableAt) == kTable; }

// Region and turn of each, in the order Samurai Warriors has them
struct Where { std::uint8_t region, turn; };
constexpr Where kWhere[dw5::kOfSw1] = {
    {9, 2},    // Yukimura: Tian Shui, beside his lord Shingen
    {10, 5},   // Keiji: Xi Liang, a wanderer among riders
    {7, 1},    // Nobunaga: Xu Chang, in the middle of it all
    {5, 1},    // Mitsuhide: Luo Yang, the old capital
    {19, 6},   // Goemon: Yong An, in the gorges
    {2, 2},    // Kenshin: Jin Yang, the north
    {15, 7},   // Oichi: Jiang Ling
    {20, 8},   // Okuni: Cheng Du, far in the west
    {18, 4},   // Kunoichi: Han Zhong, beside Yukimura
    {13, 6},   // Magoichi: Chai Sang, the south coast
    {8, 3},    // Shingen: Chang An, behind the mountains
    {0, 4},    // Masamune: Bei Ping, the far north-east
    {14, 3},   // Noh: Xiang Yang, beside Nobunaga
    {6, 7},    // Hanzo: Xia Pi
    {4, 5},    // Ranmaru: Pu Yang, beside Nobunaga
    {11, 9},   // Hideyoshi: He Fei, beside Nobunaga
    {12, 8},   // Yoshimoto: Jian Ye, by the sea
    {3, 9},    // Tadakatsu: Bei Hai, the east
    {1, 10},   // Ina: Ping Yuan, beside her father
};

// Somebody who has not turned up yet: what he can and what he is like he has from the character he is made after
void not_yet(std::uint32_t at, std::uint32_t k, std::uint32_t turn) {
    const std::uint32_t like = kFirstOfficers + dw5::made_after(k) * kOfficer;
    for (std::uint32_t i = 0; i < kOfficer; i += 4) st32(at + i, 0);
    if (!dw5::present(k + dw5::kOfDw5)) return st32(at + kWhat, what(0, kNot, kNobodys, 0, kGeneral));
    st32(at, ld32(like) & 0xFFFFFF), st16(at + kSoldiers, ld16(like + kSoldiers));
    st8(at + kTurn, static_cast<std::uint8_t>(turn + kWhere[k].turn));
    st32(at + kWhat, what(ld32(like + kWhat), kFree, kNobodys, kWhere[k].region, kGeneral));
}

}  // namespace

// 0x2EA760: the block of a campaign is there, as the disc has it
std::uint32_t campaign_made(Cpu &) {
    const std::uint32_t all = ld32(kTableAt);
    if (!dw5::on() || !all || all == kTable) return 0;
    for (std::uint32_t i = 0; i < 0x12C0; i += 4) st32(kTable + i, 0);
    copy(kTable, all, kSaved), copy(kFirstOfficers, all, kFirstSize);
    st32(kTable + kSaved + kWhat, what(0, kNot, kNobodys, 0, 0));  // 280 is nobody
    for (std::uint32_t k = 0; k < dw5::kOfSw1; ++k) not_yet(tail() + k * kOfficer, k, 0);
    st32(kTableAt, kTable);
    return 0;
}
// 0x2EA840, 0x2EA850: what lies behind the officers in the block
std::uint32_t behind_far(Cpu &c) { return moved() ? set(c.r[2], ld32(kBlock) + kInBlock + 0x11C0), c.r[31].w[0] | kReturn : 0; }
std::uint32_t behind_near(Cpu &c) { return moved() ? set(c.r[2], ld32(kBlock) + kInBlock + kSaved), c.r[31].w[0] | kReturn : 0; }
// 0x2EA680: a copy of the block is made, to begin again from there; 0x2EA66C: it has been put back
std::uint32_t campaign_kept(Cpu &) {
    if (moved()) copy(ld32(kBlock) + kInBlock, kTable, kSaved), copy(kKept, tail(), kTail);
    return 0;
}
std::uint32_t campaign_again(Cpu &) {
    if (moved()) copy(kTable, ld32(kBlock) + kInBlock, kSaved), copy(tail(), kKept, kTail);
    return 0;
}

// 0x2EAD50: which officers (a0 how they are chosen, a1, a2 where to put them, a3 how many at most). 6 is the characters and the created officers, 10 the created ones alone: who may become the
// player's ruler. Theirs stand behind these
std::uint32_t officers_listed(Cpu &c) {
    const std::uint32_t how = c.r[4].w[0], to = c.r[6].w[0];
    if (!moved() || (how != 6 && how != 10)) return 0;
    std::uint32_t n = 0;
    const auto add = [&](std::uint32_t i) { st32(to + n++ * 4, kTable + i * kOfficer); };
    for (std::uint32_t i = how == 6 ? 0 : 42; i < 46; ++i)
        if (i < 42 || ask(c, 0x1FD5B0, i - 42)) add(i);
    for (std::uint32_t k = 0; k < dw5::kOfSw1; ++k)
        if (dw5::present(k + dw5::kOfDw5) && state_of(ld32(tail() + k * kOfficer + kWhat)) != kNot) add(dw5::kEmpiresRecord + k);
    set(c.r[2], n);
    return c.r[31].w[0] | kReturn;
}

// 0x2ECDDC: he who was chosen (v1) in a historic scenario is a new ruler for this region (v0), and not the one it has
std::uint32_t new_ruler(Cpu &c) {
    if (moved() && c.r[3].w[0] - dw5::kEmpiresRecord < dw5::kOfSw1) set(c.r[2], 1);
    return 0;
}
// 0x2FCE24: a region nobody rules can be had when there is somebody for it; v0 whether this created officer is there
std::uint32_t ruler_there(Cpu &c) {
    if (moved()) set(c.r[2], 1);
    return 0;
}
// 0x2EAC1C: somebody (s1) is dismissed: a character stays a general (s0)
std::uint32_t dismissed(Cpu &c) {
    if (moved() && c.r[17].w[0] - dw5::kEmpiresRecord < dw5::kOfSw1) set(c.r[16], 1);
    return 0;
}
// 0x2ECF08: Fictional Mode has thrown everybody about
std::uint32_t thrown_about(Cpu &) {
    for (std::uint32_t k = 0; moved() && k < dw5::kOfSw1; ++k)
        if (const std::uint32_t at = tail() + k * kOfficer + kWhat; state_of(ld32(at)) < kServes) st32(at, (ld32(at) & ~(7u << 20)) | kGeneral << 20);
    return 0;
}

// ---------------------------------------------------------------- and its saves
//
// The card never hears of them. Where one of the 19 serves somebody, the save says one of the game's own officers instead, who is not there otherwise or comes last of all, with everything he has: so
// a save can be read without the disc of Samurai Warriors, with samurai = 0, by an older version and by the console. A file beside the card (.swe) has for the last saves who that was, what the save
// said before, and what belongs to the 19 themselves; a sum over the save tells whether it is still that one. When nothing fits, they turn up as new people from the next turn on.
namespace {

constexpr std::uint32_t kImage = 0x10F30, kHead = 0xD8, kHeadEach = 0x50, kCampaignAt = 0x1C8, kCampaignEach = 0x16E0, kBattleAt = 0x4670, kBattleEach = 0x4170, kSaves = 3, kNow = 3;  // the three places of the card, and the one of now
constexpr std::uint32_t kToCard = 0x4D7FC0, kHeadRuler = 0x32, kInterrupted = 2, kValid = 0x130;
constexpr std::uint32_t kMostChanges = 192, kMostNotes = 12;

struct Change { std::uint32_t at, was; };  // four bytes of the save, counted from the beginning of its part (its head, its campaign, its battle behind one another)
struct Note {
    std::uint32_t sum, many;
    std::array<std::uint8_t, kTail> men;
    std::array<Change, kMostChanges> changes;
};
struct Notes {
    std::uint32_t mark = 0x31455753, version = 1, many = 0;
    std::array<Note, kMostNotes> notes{};
};
std::string notes_path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + ".swe"; }
Notes &notes() {
    static Notes all = [] {
        Notes n;
        if (std::FILE *f = os::open(notes_path(), "rb")) {
            Notes is;
            if (std::fread(&is, sizeof is, 1, f) == 1 && is.mark == n.mark && is.version == n.version && is.many <= kMostNotes) n = is;
            std::fclose(f);
        }
        return n;
    }();
    return all;
}
void keep_notes() {
    if (notes_path().empty()) return;
    std::vector<std::uint8_t> file(sizeof(Notes));
    std::memcpy(file.data(), &notes(), sizeof(Notes));
    files::keep(notes_path(), std::move(file));
}

// One of the three in an image of the card at `image`
struct Save {
    std::uint32_t image, which;
    std::uint32_t head() const { return image + kHead + which * kHeadEach; }
    std::uint32_t campaign() const { return image + kCampaignAt + which * kCampaignEach; }
    std::uint32_t battle() const { return image + kBattleAt + which * kBattleEach; }
    bool there() const { return ld8(head()) != 0; }
    bool interrupted() const { return ld8(head()) == kInterrupted; }
    std::uint32_t officer(std::uint32_t i) const { return campaign() + kInBlock + i * kOfficer; }
    std::uint32_t place_of(std::uint32_t at) const { return at < campaign() ? at - head() : at < battle() ? kHeadEach + at - campaign() : kHeadEach + kCampaignEach + at - battle(); }
    std::uint32_t at(std::uint32_t place) const { return place < kHeadEach ? head() + place : place < kHeadEach + kCampaignEach ? campaign() + place - kHeadEach : battle() + place - kHeadEach - kCampaignEach; }
    std::uint32_t sum() const {
        std::uint32_t h = 2166136261u;
        for (std::uint32_t i = 0, n = kHeadEach + kCampaignEach + (interrupted() ? kBattleEach : 0); i < n; ++i) h = (h ^ ld8(at(i))) * 16777619u;
        return h;
    }
    // Every place where the number of an officer stands: the ruler in the head, those of the 16 forces, who is in the battle, whose proposals are on the table and what about; whom the battle has taken
    template <class F> void numbers(F &&f) const {
        f(head() + kHeadRuler);
        for (std::uint32_t i = 0; i < 16; ++i) f(campaign() + 0x180 + i * 0x34 + 0x1C);
        for (std::uint32_t side = 0; side < 2; ++side)
            for (std::uint32_t i = 0; i < 9; ++i) f(campaign() + 0x1640 + side * 0x18 + i * 2);
        for (std::uint32_t i = 0; i < 4; ++i) f(campaign() + 0x1694 + i * 2);
        for (std::uint32_t i = 0; i < 24; ++i) f(campaign() + 0x16AC + i * 2);
        for (std::uint32_t i = 0; interrupted() && i < 9; ++i) f(battle() + 4 + 0x1A + i * 2);
    }
};
std::uint32_t kept_at(std::uint32_t place) { return kPlaces + place * kPlaceRoom; }

// The image is about to be written to the card: nobody of ours is left in it
void without_us(const Save &s) {
    Note n{};
    for (std::uint32_t i = 0; i < kTail; ++i) n.men[i] = ld8(kept_at(s.which) + i);
    const auto change = [&](std::uint32_t at, std::uint32_t v) {  // (at: on four bytes)
        if (ld32(at) == v || n.many >= kMostChanges) return;
        n.changes[n.many++] = {s.place_of(at), ld32(at)}, st32(at, v);
    };
    std::array<std::uint32_t, dw5::kOfSw1> stands{};  // who stands in for each
    const auto stand_in = [&](std::uint32_t k) {
        if (stands[k]) return stands[k];
        std::uint32_t best = 0, late = 0;
        for (std::uint32_t i = 46; i < kOfficers; ++i) {
            const std::uint32_t is = state_of(ld32(s.officer(i) + kWhat)), turn = is == kNot ? 256 : is == kFree ? 1 + ld8(s.officer(i) + kTurn) : 0;
            bool taken = false;
            s.numbers([&](std::uint32_t at) { taken |= ld16(at) == i; });
            if (turn > late && !taken) best = i, late = turn;
        }
        if (!best) return 0u;
        for (std::uint32_t i = 0; i < kOfficer; i += 4) change(s.officer(best) + i, ld32(kept_at(s.which) + k * kOfficer + i));
        return stands[k] = best;
    };
    for (std::uint32_t k = 0; k < dw5::kOfSw1; ++k)
        if (const std::uint32_t is = state_of(ld32(kept_at(s.which) + k * kOfficer + kWhat)); is > kHere && is < kNot) stand_in(k);
    s.numbers([&](std::uint32_t at) {
        const std::uint32_t k = ld16(at) - dw5::kEmpiresRecord, word = at & ~3u, by = (at & 2) * 8;
        if (k >= dw5::kOfSw1) return;
        const std::uint32_t is = stand_in(k);
        change(word, (ld32(word) & ~(0xFFFFu << by)) | (is ? is : kOfficers) << by);
    });
    n.sum = s.sum();
    Notes &all = notes();
    std::uint32_t at = 0;
    while (at < all.many && all.notes[at].sum != n.sum) ++at;
    if (at == all.many) all.many = std::min(all.many + 1, kMostNotes), at = all.many - 1;
    for (; at; --at) all.notes[at] = all.notes[at - 1];  // the newest stands first
    all.notes[0] = n;
    std::fprintf(stderr, "[samurai] save %u goes to the card with %u changes\n", s.which + 1, n.many);
}
// The image has come from the card (or has just gone there)
void with_us(const Save &s) {
    const std::uint32_t kept = kept_at(s.which), sum = s.there() ? s.sum() : 0;
    for (std::uint32_t i = 0; i < kPlaceRoom; i += 4) st32(kept + i, 0);
    if (!s.there()) return;
    for (std::uint32_t k = 0; k < notes().many; ++k) {
        const Note &n = notes().notes[k];
        if (n.sum != sum) continue;
        for (std::uint32_t i = n.many; i-- > 0;) st32(s.at(n.changes[i].at), n.changes[i].was);
        for (std::uint32_t i = 0; i < kTail; ++i) st8(kept + i, n.men[i]);
        st32(kept + kValid, 1);
        return;
    }
    std::fprintf(stderr, "[samurai] save %u was made without them\n", s.which + 1);
}

}  // namespace

// 0x2E9E10: the campaign of now has been written into its place among the saves (still in the memory)
std::uint32_t campaign_written(Cpu &) {
    if (moved()) copy(kept_at(kNow), tail(), kTail), st32(kept_at(kNow) + kValid, 1);
    return 0;
}
// 0x2EA028: and it has been read from there
std::uint32_t campaign_read(Cpu &c) {
    if (!moved()) return 0;
    if (ld32(kept_at(kNow) + kValid) == 1) return copy(tail(), kept_at(kNow), kTail), 0;
    const std::uint32_t turn = ask(c, 0x2E7790) & 0xFF;
    for (std::uint32_t k = 0; k < dw5::kOfSw1; ++k) not_yet(tail() + k * kOfficer, k, turn);
    std::fprintf(stderr, "[samurai] they are new in this campaign, from turn %u on\n", turn + 1);
    return 0;
}
// 0x13BEB0: one of the three (a0) becomes the one of now
std::uint32_t save_chosen(Cpu &c) {
    if (dw5::on() && c.r[4].w[0] < kSaves) copy(kept_at(kNow), kept_at(c.r[4].w[0]), kPlaceRoom);
    return 0;
}
// 0x13B5AC, 0x13B678, the two ends of 0x13B490: the card's new content is ready (s2 what for: 5 a campaign, 7 a battle in between)
std::uint32_t card_ready(Cpu &c) {
    if (!dw5::on()) return 0;
    if (const std::uint32_t which = ld16(kToCard + 6); (c.r[18].w[0] == 5 || c.r[18].w[0] == 7) && which < kSaves) copy(kept_at(which), kept_at(kNow), kPlaceRoom);
    bool any = false;
    for (std::uint32_t i = 0; i < kSaves; ++i)
        if (const Save s{kToCard, i}; s.there() && ld32(kept_at(i) + kValid) == 1) without_us(s), any = true;
    if (any) keep_notes();
    return 0;
}
// 0x13B140, 0x13B2B0: the card's content (a0) becomes the game's
std::uint32_t card_taken(Cpu &c) {
    for (std::uint32_t i = 0; dw5::on() && i < kSaves; ++i) with_us({c.r[4].w[0], i});
    return edited::taken_empires(c);
}

// 0x34C284: the same question, and the number stands on the stack
std::uint32_t officer_offered(Cpu &c) {
    if (officer(ld32(c.r[29].w[0] + 0x19C))) set(c.r[2], 1);
    return 0;
}

bool officer(std::uint32_t number) { return number - dw5::kEmpiresRecord < dw5::kOfSw1 && dw5::on(); }

}  // namespace dw4ce::samurai
