// Dynasty Warriors 4 Complete Edition: what large squads need beyond the raised limits (see dw4ce.cpp for how hooks work).
//
// Tests: DW4_CROWD_TRACE=<file>:<from>:<to> writes the characters, their member records and the squads at every frame between two frames
// (native/tools/crowd.py reads it); DW4_SOUND_LOG=<file> writes every sound the game asks for.

#include "dw4ce.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce::crowd {

using namespace ps2;

namespace {

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }

}  // namespace

// Everybody at this moment: a head of four words (mark, frame, how many people, where the member records are), the characters, their member
// records and the squads as they are in memory, and for each person the numbers that need more than their byte: whose member record he
// has, his horse or rider, and whose record the one with his number is (16 bits each, the fourth is free)
bool snapshot(std::vector<std::uint32_t> &out) {
    const std::uint32_t table = ld32(here().characters), first = members(), n = people();
    if (table < 0x100000u || table >= kRamSize) return false;
    const std::uint32_t a = n * here().character_size / 4, b = n * here().member_size / 4, c = kSquadCount * kSquadSize / 4;
    out.resize(4 + a + b + c + n * 2);
    out[0] = running() == Game::Empires ? 0x46574354u : 0x33574354u, out[1] = static_cast<std::uint32_t>(frame_count()), out[2] = n, out[3] = first;
    std::memcpy(out.data() + 4, g_ram + table, a * 4);
    std::memcpy(out.data() + 4 + a, g_ram + first, b * 4);
    std::memcpy(out.data() + 4 + a + b, g_ram + here().squads, c * 4);
    std::uint32_t *w = out.data() + 4 + a + b + c;
    for (std::uint32_t i = 0; i < n; ++i, w += 2) {
        const std::uint32_t man = table + i * here().character_size;
        w[0] = ld8_wide(man + 0x1AE) | ld8_wide(man + 0x1AF) << 16, w[1] = ld8_wide(first + i * here().member_size + 9);
    }
    return true;
}

namespace {

void trace_frame() {
    static const char *spec = std::getenv("DW4_CROWD_TRACE");
    if (!spec) return;
    static std::uint64_t from = 0, to = 0;
    static std::FILE *file = [] {
        std::string text = spec;
        const std::size_t b = text.rfind(':'), a = text.rfind(':', b - 1);
        from = std::strtoull(text.c_str() + a + 1, nullptr, 10), to = std::strtoull(text.c_str() + b + 1, nullptr, 10);
        return std::fopen(text.substr(0, a).c_str(), "wb");
    }();
    const std::uint64_t now = frame_count();
    if (!file || now < from || now > to) return;
    std::vector<std::uint32_t> out;
    if (!snapshot(out)) return;
    std::fwrite(out.data(), 4, out.size(), file);
    if (now == to) std::fclose(file), file = nullptr;
}

std::FILE *sound_log() {
    static std::FILE *file = [] { const char *name = std::getenv("DW4_SOUND_LOG"); return name ? std::fopen(name, "w") : nullptr; }();
    return file;
}

constexpr std::uint32_t kReturn = 1u;

// ---------------------------------------------------------------- the sounds of a crowd
//
// With 192 soldiers the game asks for 70 to 150 sounds a second and up to 25 in a frame, often the same one several times over: added up they went past
// the loudest sample there is, which crackles, and the voices of the sound chip ran out. With raised limits the sounds of a frame that have a place in
// the battle are collected, and what a battle of the original would have had of them is played.
struct Sound {
    std::uint32_t bank, number, volume, direction, pitch;  // Empires: with one kind of output how loud left and right instead of volume and direction
    int way;     // which of the two routines plays it (Addresses::sound_play)
    float away;  // from the nearest player, squared
};
std::vector<Sound> g_wanted;
// How a battle of the original sounds, taken from the owner's own on PCSX2 (2026-12-22): 18 sounds a second, 30 to 68 in its busiest seconds and up to 7
// in one frame, nearly all of them close by. The rules here keep that for what happens around the player and make a background of the rest:
//  - the player's own blows and steps are always heard;
//  - close by, blows and cries have a large share of their own, which can be saved up for the moment when a whole crowd is hit;
//  - steps have a small one, so they never take the place of a blow;
//  - far away few sounds are left, each waits until it has died away and then a while that is never the same, and they are quieter the farther off.
// (Before, all shared 24 a second, at most 4 in a frame and the same one not within 5: more than half of the blows beside the player were missing.)
enum class Heard { own, blow, cry, step };
Heard kind_of_sound(std::uint32_t bank) {  // the same numbers in both programs; 3 are blows of others, 9 and the rest are rare
    return bank == 2 || bank == 4 ? Heard::own : bank == 5 ? Heard::step : bank == 6 || bank == 10 ? Heard::cry : Heard::blow;
}
constexpr float kClose = 700.0f;          // so close
constexpr std::size_t kInFrame = 7;       // at most in one frame, the player's own not counted
//
// That is as much as the original's sound driver can play. With more sounds at once (settings().sounds, 2 to 8 times) what is close gets as many
// times more, and a blow that hits ten men sounds like several: the same sound may then be started that many times in a frame, each a little
// different in pitch. What is far away stays the background it is.
struct Share { float rate, most, left; };  // sounds a frame over time, how many of them can be saved up, and what there is
constexpr Share kShares[4] = {{0.6f, 16, 16}, {0.1f, 3, 3}, {0.08f, 3, 3}, {0.025f, 1, 1}};  // close: blows and cries, steps; far: the same
Share g_shares[4] = {kShares[0], kShares[1], kShares[2], kShares[3]};
constexpr std::uint64_t kSameAfter[4] = {1, 2, 10, 8};    // frames before the same sound starts again close to a player, by its kind
constexpr std::uint64_t kFarAfter = 28, kFarLonger = 40;  // and far away: so many, and up to so many more
std::uint32_t g_dice = 0x2545F491;
std::uint32_t dice(std::uint32_t sides) {
    g_dice ^= g_dice << 13, g_dice ^= g_dice >> 17, g_dice ^= g_dice << 5;
    return g_dice % sides;
}
std::uint64_t g_budget_at = 0;
std::map<std::uint32_t, std::uint64_t> g_last, g_free;  // when each sound was started, and when it may start again far away
std::uint64_t g_kept = 0, g_dropped = 0;
// Many sounds at once add up to more than the output can hold, and the volume limiter then turns everything down, the music too. So with more than the
// original's each one starts quieter the more have just started, so that together they stay about as loud as 14. The player's own give way by less.
constexpr float kPlainMany = 14, kFade = 24;  // so many are as loud as ever; frames in which a sound fades out of the count
float g_many = 0;
// Copies of one recording that begin at the same instant add up peak on peak, which the limiter answers by turning the music down. The men a blow hits
// are heard one after the other instead, within three frames.
struct Later { std::uint64_t at; Sound sound; };
std::vector<Later> g_later;

bool limited() { return settings().troops > 24 || settings().squad > 0; }

// Xtreme Legends: the message pair the game's own routine at 0x1998C0 makes of a sound: program, volume and direction, then the note. The queue
// holds 127 messages for the sound driver.
void play(const Cpu &c, const Sound &s) {
    if (const std::uint32_t routine = here().sound_play[s.way]) {
        Guest g(c);
        g.arg(0, s.bank), g.arg(1, s.number), g.arg(2, s.volume), g.arg(3, s.direction), g.arg(4, s.pitch), g.arg(5, 0x7FF);
        g.call(routine);
        return;
    }
    const std::uint32_t queue = here().sound_queue, bank = s.bank & 15, volume = s.volume & 0x7F;
    const std::uint32_t n = ld32(here().sound_queued);
    if (!ld32(here().sound_ready) || n + 2 > 0x7F) return;
    st32(queue + n * 4, 0x80000000u | bank << 24 | 0x70000000u | (s.number & 0x3FFFu) << 14 | volume << 7 | (s.direction & 0xFFu));
    st32(queue + n * 4 + 4, 0x40000000u | bank << 24 | (s.pitch & 0xFFu) << 14 | 0x3F80u | volume);
    st32(here().sound_queued, n + 2);
}

void play_wanted(const Cpu &c) {
    const std::uint64_t now = frame_count();
    const int more = std::clamp(settings().sounds, 1, kMostSounds);
    if (now < g_budget_at || now > g_budget_at + 600) std::copy_n(kShares, 4, g_shares), g_last.clear(), g_free.clear();  // another state was loaded, or a pause
    else
        for (int i = 0; i < 4; ++i) {
            float times = i == 0 ? static_cast<float>(more) : i == 2 ? std::max(1.0f, static_cast<float>(more) / 2) : 1.0f;
            if (i >= 2) times *= static_cast<float>(settings().reach);  // more of what is far away can be heard
            g_shares[i].left = std::min(kShares[i].most * times, g_shares[i].left + kShares[i].rate * times * static_cast<float>(now - g_budget_at));
        }
    g_many = now < g_budget_at ? 0 : g_many * std::exp(static_cast<float>(g_budget_at) / kFade - static_cast<float>(now) / kFade);
    g_budget_at = now;
    for (const Later &l : g_later) if (l.at <= now && l.at + 3 >= now) play(c, l.sound);
    std::erase_if(g_later, [&](const Later &l) { return l.at <= now || l.at > now + 3; });
    if (g_wanted.empty()) return;
    const auto rank = [](const Sound &s) { return kind_of_sound(s.bank) == Heard::own ? 0 : kind_of_sound(s.bank) == Heard::step ? 2 : 1; };
    std::stable_sort(g_wanted.begin(), g_wanted.end(), [&](const Sound &a, const Sound &b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a.away < b.away; });
    std::size_t played = 0;
    std::map<std::uint32_t, int> copies;  // of each sound in this frame
    for (Sound &s : g_wanted) {
        const std::uint32_t key = s.bank << 16 | s.number;
        const Heard kind = kind_of_sound(s.bank);
        const float away = std::sqrt(s.away);
        const bool close = away < kClose;
        Share &share = g_shares[(close ? 0 : 2) + (kind == Heard::step)];
        const auto last = g_last.find(key), free = g_free.find(key);
        const std::uint64_t since = last == g_last.end() ? 1000 : now - last->second;
        const bool crowd = close && more > 1 && kind != Heard::step;  // several of the same are several men
        const int most = kind == Heard::cry ? std::min(more, 2) : more;  // a cry lasts a second: many of the same one are a choir
        const bool again = crowd ? copies[key] >= most || (kind == Heard::cry && since < 6 && !copies[key]) : close ? since < kSameAfter[static_cast<int>(kind)] : free != g_free.end() && now < free->second;
        if (again || (kind != Heard::own && (played >= kInFrame * static_cast<std::size_t>(more) || share.left < 1))) {
            ++g_dropped;
            continue;
        }
        if (kind != Heard::own) share.left -= 1, ++played;
        const int copy = copies[key]++;
        if (more > 1) {  // fuller, not as many times louder
            g_many += 1;
            float loud = crowd ? 1.0f / (1.0f + 0.5f * static_cast<float>(copy)) : 1.0f;
            if (g_many > kPlainMany) loud *= std::pow(kPlainMany / g_many, kind == Heard::own ? 0.2f : 0.5f);
            if (!s.way && !here().sound_play[0]) loud = std::sqrt(loud);  // Xtreme Legends' driver makes the loudness of a sound from the square of its volume (measured)
            s.volume = static_cast<std::uint32_t>(static_cast<float>(s.volume) * loud + 0.5f);
            if (s.way) s.direction = static_cast<std::uint32_t>(static_cast<float>(s.direction) * loud + 0.5f);  // there these two are left and right
        }
        if (crowd && (copy || since < 6)) s.pitch = std::clamp<std::uint32_t>(s.pitch + dice(3) - 1, 1, 126);
        else if (!close || (kind == Heard::cry && since < 60)) s.pitch = std::clamp<std::uint32_t>(s.pitch + dice(5) - 2, 1, 126);  // the same voice again, but not quite
        if (!close) {
            const float loud = std::sqrt(kClose / away);
            s.volume = static_cast<std::uint32_t>(static_cast<float>(s.volume) * loud);
            if (s.way) s.direction = static_cast<std::uint32_t>(static_cast<float>(s.direction) * loud);  // there these two are left and right
        }
        g_last[key] = now, g_free[key] = now + kFarAfter + dice(kFarLonger), ++g_kept;
        if (crowd && copy) g_later.push_back({now + 1 + static_cast<std::uint64_t>(copy - 1) % 3, s});
        else play(c, s);
        if (std::FILE *f = sound_log()) std::fprintf(f, "%llu start %u %u %u %.0f %u\n", static_cast<unsigned long long>(now), s.bank, s.number, s.pitch, static_cast<double>(away), s.volume);
    }
    g_wanted.clear();
}

// How many sounds of each bank the sound driver plays at once. Xtreme Legends' driver (KOEISND.IRX) keeps a record of 0x558 bytes for each of the 16
// banks, which begins with the bank's importance (100) and that number: 5 for the player's own blows, 8 for those of others, 7 for cries. One more, and
// the oldest is cut off, even when it has just begun. The chip has 48 voices, of which a battle never used more than 34. The synthesizer reads the
// number each time a sound starts, so it can be changed at any time. The numbers come from the game's tables, for one and for two players.
constexpr std::uint32_t kBankTable = 0x3167F0, kBankTableTwo = 0x316800, kBankRecords = 0x6F7C, kBankRecord = 0x558;
constexpr int kVoices = 48;
void allow_sounds() {
    static bool raised = false;
    const int more = std::clamp(settings().sounds, 1, kMostSounds);
    set_spare_voices((more - 1) * 30);  // 258 voices with the chip's own; the owner's densest battle asked for 202 sounds at once, 84 of them close by
    if (running() != Game::Xl || (more == 1 && !raised)) return;
    std::uint8_t *driver = iop_module("KOEISND");
    if (!driver) return;
    for (std::uint32_t bank = 2; bank <= 10; ++bank) {
        if (bank >= 7 && bank <= 9) continue;  // the menus, the officers' words and the horn: few at a time on purpose
        std::uint8_t *record = driver + kBankRecords + bank * kBankRecord;
        const int one = ld8_wide(kBankTable + bank), two = ld8_wide(kBankTableTwo + bank), own = two_players() ? two : one;
        bool known = false;  // set by the game from these tables, or by this
        for (int times = 1; times <= kMostSounds; ++times) known |= record[1] == std::min(one * times, kVoices) || record[1] == std::min(two * times, kVoices);
        if (record[0] != 100 || !own || own > 16 || !known) continue;
        const int now = std::min(own * more, kVoices);
        if (std::FILE *f = sound_log(); f && record[1] != now) std::fprintf(f, "%llu bank %u: %d at once, it was %u\n", static_cast<unsigned long long>(frame_count()), bank, now, record[1]);
        record[1] = static_cast<std::uint8_t>(now);
    }
    raised = more > 1;
}

constexpr float kNobodyThere = 1e12f;
float g_away = 0;

// A scene of the story (Lu Bu at Hu Lao Gate): there is no crowd in it and no player, the game listens from the scene's camera (0x1979E0, Empires 0x191900) and every
// sound was put there on purpose. All of them stay the game's own. (Until 1.8 they counted as endlessly far from the player: left out, or at 3 of 127.)
constexpr std::uint32_t kScene = 8;
bool scene_runs() { return ld32(here().flags) & kScene; }

float from_player(std::uint32_t at) {
    const float x = ldf(at), z = ldf(at + 8);
    float least = kNobodyThere;
    for (std::uint32_t i = 0; i < (two_players() ? 2u : 1u); ++i) {
        const std::uint32_t member = ld32(here().players + i * 4);
        if (member < members() || member >= members() + people() * here().member_size) continue;
        const std::uint32_t e = ld32(here().characters) + ld8_wide(member + 9) * here().character_size;
        const float dx = ldf(e) - x, dz = ldf(e + 8) - z;
        least = std::min(least, dx * dx + dz * dz);
    }
    return least;
}

// The noise of the crowd is one endless sound, as loud as there are soldiers (of 128, the most the original has room for), and the music goes down
// by that number / 384 of its volume. Nothing keeps either within its limits: with 200 to 400 soldiers the noise ran over its 127 steps and began
// again at nothing, and the music went below zero and came back at full volume, whatever the sound options say, over and over.
constexpr std::uint32_t kSoldierRoom = 0x7C14, kOriginalRoom = 0x80;
// The noise of the crowd: a step for everybody within hearing up to 40, then one for 8 more, as loud as in the original's battles (20 to 60 there)
constexpr std::uint32_t kPlainNoise = 40, kMorePeople = 8, kLoudest = 60;
constexpr float kHearing = 2000.0f;

// ---------------------------------------------------------------- who stands where
//
// All of this only runs with larger squads or more soldiers than the original; with the original numbers the game's own code does everything.
constexpr std::uint32_t kMemberSquad = 0, kMemberTarget = 4, kMemberCharacter = 9, kMemberFlags = 0x34;
constexpr std::uint32_t kGone = 6;  // member flags: dead or on the way out
constexpr std::uint32_t kSquadSide = 0x4E, kSquadFlags = 0x5C, kSquadHidden = 0x80, kSquadLeader = 0x60;
constexpr std::uint32_t kStateRun = 0xC, kStateMiddle = 0xD;

// DW4_CROWD_OFF=push,target,contact: leaves parts of this to the game, to compare
bool part(const char *name) {
    static const std::string off = [] { const char *v = std::getenv("DW4_CROWD_OFF"); return std::string(v ? v : ""); }();
    return off.empty() || off.find(name) == std::string::npos;
}

struct Man {
    std::uint32_t member = 0, at = 0, squad = 0;  // at: the character's record
    float x = 0, y = 0, z = 0;
    int side = 0;
    bool player = false;
    int followed = 0;  // how many go for this one
    bool officer = false, archer = false;
    int target = -1;   // the one he really goes for
};
std::vector<Man> g_men;
int g_man_of[kNumbers];  // by character
std::uint64_t g_men_at = ~0ull;

// Every kind of soldier has a routine of its own: noted by character whenever it runs for him
enum Kind : std::uint8_t { kFoot, kOfficer, kLine, kRider, kArcher, kUnknown };
Kind g_kind[kNumbers];
std::uint64_t g_kind_at[kNumbers];
void seen(std::uint32_t character, Kind kind) { g_kind[character] = kind, g_kind_at[character] = frame_count() + 1; }
Kind kind_of(std::uint32_t character) {
    const std::uint64_t at = g_kind_at[character], now = frame_count() + 1;
    return at && now >= at && now - at < 120 ? g_kind[character] : kUnknown;
}

Man *man(std::uint32_t member) {
    const std::uint32_t i = character_of(member);
    const int k = i != kNobody ? g_man_of[i] : -1;
    return k >= 0 && g_men[k].member == member ? &g_men[k] : nullptr;
}
bool is_player(std::uint32_t member) { return member == ld32(here().players) || ((two_players()) && member == ld32(here().players + 4)); }

float between(const Man &a, const Man &b) { return std::hypot(a.x - b.x, a.z - b.z); }

// The enemy somebody really goes for. The word in his record stays when he marches on, and starts out as the player.
int find_target(const Man &m) {
    const Man *t = man(ld32(m.member + kMemberTarget));
    const std::uint32_t state = state_of(m.member);
    return t && t->side != m.side && (state == 1 || state >= 8 || m.archer) && between(m, *t) < 1500.0f ? static_cast<int>(t - g_men.data()) : -1;
}
Man *goes_for(const Man &m) { return m.target >= 0 ? &g_men[m.target] : nullptr; }

// Everyone alive on the field, once a frame
void look_around() {
    const std::uint64_t now = frame_count();
    if (now == g_men_at) return;
    g_men_at = now;
    g_men.clear();
    std::fill(std::begin(g_man_of), std::end(g_man_of), -1);
    const std::uint32_t table = ld32(here().characters), count = people();
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t at = table + i * here().character_size, member = members() + i * here().member_size;
        if (i == kNobody || ld8_wide(at + 0x1AE) != i || ld8_wide(member + kMemberCharacter) != i) continue;
        const std::uint32_t squad = ld32(member + kMemberSquad);
        if (!is_squad(squad) || (ld32(member + kMemberFlags) & kGone) || static_cast<std::int16_t>(ld16(at + 0x1DE)) <= 0) continue;
        g_man_of[i] = static_cast<int>(g_men.size());
        g_men.push_back({member, at, squad, ldf(at), ldf(at + 4), ldf(at + 8), ld8(squad + kSquadSide), is_player(member), 0,
                         kind_of(i) == kOfficer || kind_of(i) == kRider, kind_of(i) == kArcher});
    }
    for (Man &m : g_men)
        if ((m.target = find_target(m)) >= 0) ++g_men[m.target].followed;
}

// The game's own tests for somebody who can be fought, besides being alive
bool in_reach(const Man &m) {
    if (ld32(m.squad + kSquadFlags) & kSquadHidden) return false;
    const int cx = static_cast<int>(m.x / 5000.0f), cz = static_cast<int>(m.z / 5000.0f);
    if (cx < 0 || cz < 0 || cx > 31 || cz > 31) return false;
    const std::uint32_t cell = ld32(here().cells + static_cast<std::uint32_t>(cx * 0x80 + cz * 4));
    return cell && !(ld8(cell + 0x22) & 2);
}

void stand(const Cpu &c, std::uint32_t member) {  // his feet stop
    Guest g(c);
    g.arg(0, member), g.arg(1, 0), g.argf(0, 0), g.argf(1, 0);
    g.call(here().stop_feet);
}
bool wall_between(const Cpu &c, const Man &a, const Man &b) { return dw4ce::wall_between(c, a.x, a.z, b.x, b.z); }

// ---------------------------------------------------------------- whom a soldier fights
//
// The game gives every squad an enemy squad, and each soldier the man of about his own rank in it, wherever that one stands; whoever is within 750
// units of a player goes for the player instead. With 24 soldiers about 4 or 5 were after the player at once; with 192 it was 60 to 70, who ran past
// everybody in front of them to get there. Here a soldier takes the nearest man of his squad's enemy, or of any other enemy squad close by, each a
// little farther off for everybody already on him, and only so many go for a player.
//
// With twenty men in a squad and a dozen squads in one place that was still not enough (the owner, 2026-12-22: "tons of allies focus on one stray
// soldier" while whole groups are left to the player). So there is a number of people for one man, more for an officer; the nearest stay on him and
// the others look farther around, first for those who are after a player of their side. And it holds for every kind of soldier, archers and spearmen
// too, and for the squads that only have the player's squad as their enemy because the game names it when nobody was given to them.
constexpr float kNearby = 1000.0f;    // how far off a man of another squad counts (the game takes nobody much farther away than this)
constexpr float kPerFollower = 120.0f, kPerFollowerPlayer = 50.0f;
constexpr int kEnough = 3, kEnoughOfficer = 7, kEnoughPlayer = 12;  // as many on one man, then he is as good as so much farther away:
constexpr float kTooMany = 400.0f;
constexpr float kHelp = 200.0f;       // how much nearer somebody counts who is after a player of one's own side
constexpr float kOtherSquad = 60.0f;  // his own squad's enemy first when it makes no difference
constexpr float kPlayerPull = 750.0f;
// A player is no exception to this, only more tempting: the first few go for him also with somebody else nearer, as in the original, and after that
// every man of his side close by draws off some. There is no limit: alone in an enemy base he has everybody there after him.
constexpr int kAlways = 5;
constexpr float kPlayerFirst = 300.0f;
constexpr int kStrikers = 2, kMostStrikers = 4;  // ordinary soldiers striking at one player at a time: one more for every kMoreStrikers after him
constexpr int kMoreStrikers = 15;
constexpr std::uint64_t kNextStrike = 30;  // frames between two of them starting

int enough(const Man &b) { return b.player ? kEnoughPlayer : b.officer ? kEnoughOfficer : kEnough; }

// others: how many are on him before a
float cost(const Man &a, const Man &b, std::uint32_t enemy_squad, int others) {
    const int over = others - enough(b) + 1;
    float far = between(a, b) + (b.player ? kPerFollowerPlayer : kPerFollower) * static_cast<float>(others) + (b.squad == enemy_squad ? 0.0f : kOtherSquad);
    if (over > 0) far += kTooMany + kPerFollower * static_cast<float>(over);
    if (b.player && others < kAlways) far -= kPlayerFirst;
    if (const Man *t = goes_for(b); t && t->player && t->side == a.side) far -= kHelp;
    return far;
}

// How many of those who go for b are nearer to him than a: they stay, and a is one too many when they are enough
int nearer(const Man &a, const Man &b) {
    int n = 0;
    const float far = between(a, b);
    for (const Man &m : g_men)
        if (&m != &a && m.side == a.side && goes_for(m) == &b && between(m, b) < far) ++n;
    return n;
}

Man *choose(const Cpu &c, const Man &a, float reach, bool ordered_too) {
    const std::uint32_t enemy_squad = ld32(a.squad), current = ld32(a.member + kMemberTarget);
    struct Choice {
        float cost;
        Man *man;
    };
    static std::vector<Choice> found;
    found.clear();
    for (Man &b : g_men) {
        if (b.side == a.side || b.side > 1 || std::fabs(a.y - b.y) > 250.0f) continue;
        const bool ordered = ordered_too && b.squad == enemy_squad;
        if (!ordered && (b.player || between(a, b) > reach)) continue;
        found.push_back({cost(a, b, enemy_squad, b.member == current && goes_for(a) == &b ? b.followed - 1 : b.followed), &b});
    }
    std::sort(found.begin(), found.end(), [](const Choice &p, const Choice &q) { return p.cost < q.cost; });
    int looks = 0;
    for (const Choice &f : found) {
        if (!in_reach(*f.man)) continue;
        if (ordered_too && f.man->squad == enemy_squad) return f.man;  // the game never asked for a clear way to him
        if (++looks > 5) break;
        if (!wall_between(c, a, *f.man)) return f.man;
    }
    return nullptr;
}

void take(const Man &a, Man &b) {
    if (Man *before = goes_for(a); before && before->followed > 0) --before->followed;
    ++b.followed;
    g_men[&a - g_men.data()].target = static_cast<int>(&b - g_men.data());
    st32(a.member + kMemberTarget, b.member);
}

std::uint32_t g_soldier = 0;  // the ordinary soldier the game is choosing for

int turns_on(const Man &player) { return std::min(kStrikers + std::max(player.followed - kEnoughPlayer, 0) / kMoreStrikers, kMostStrikers); }

// How many go in to strike this one or are at it
int strikers_on(const Man &enemy, const Man *without) {
    int n = 0;
    for (const Man &m : g_men)
        if (&m != without && m.side != enemy.side && between(m, enemy) < 300.0f && goes_for(m) == &enemy &&
            (static_cast<std::int16_t>(ld16(m.at + 0x40)) >= 0x96 || state_of(m.member) == here().state_go_in)) ++n;
    return n;
}

// ---------------------------------------------------------------- waiting for a turn
//
bool held_up(const Man &a, const Man &enemy);

// Somebody who does not strike at once steps some 150 units to the left or the right of his enemy, the way drawn by lot every time. A few men do that
// now and then; in a ring of fifty everybody walks to and fro on the spot, into his neighbours. Here a man goes on the way he went the last time, and
// only where there is room. With no room he goes in and strikes when it is his turn, or stands and waits: before that a ring of fifty stood around
// the one in the middle and hardly anybody ever struck.
constexpr std::uint32_t kMemberTimer = 0x30;
constexpr std::uint32_t kStateRight = 0xA, kStateLeft = 0xB, kStateWait = 1;
std::uint32_t g_way[kNumbers];  // by character: the state of his last step
std::uint64_t g_way_at[kNumbers];

bool room_beside(const Man &a, const Man &enemy, std::uint32_t way, float reach, float *x = nullptr, float *z = nullptr) {
    const float dx = enemy.x - a.x, dz = enemy.z - a.z, away = std::max(std::hypot(dx, dz), 1.0f), sign = way == kStateRight ? 1.0f : -1.0f;
    const float sx = sign * dz / away, sz = -sign * dx / away;
    for (const Man &m : g_men) {
        if (&m == &a || &m == &enemy || std::fabs(m.y - a.y) > 160.0f) continue;
        const float rx = m.x - a.x, rz = m.z - a.z, along = rx * sx + rz * sz;
        if (along > 10.0f && along < reach && std::fabs(rx * sz - rz * sx) < 75.0f) return false;
    }
    if (x) *x = a.x + sx * reach, *z = a.z + sz * reach;
    return true;
}

// ---------------------------------------------------------------- squads that meet on the march
//
// A marching squad only looks for the enemy squad it was given, and its soldiers look at nobody. Where a dozen squads meet, most have no opponent and
// walk through each other. Here a marching soldier fights an enemy right in front of him, as long as his squad is not far, and goes on when the way
// is clear.
constexpr float kContact = 260.0f, kLeash = 1200.0f;

std::uint32_t contact(Cpu &c, std::uint32_t member, std::uint32_t order, std::uint32_t fight, Kind kind) {
    seen(ld8_wide(member + kMemberCharacter), kind);
    if (!limited() || !part("contact") || !(order == 1 || order == 2 || order == 3 || order == 0xE)) return 0;
    look_around();
    const Man *a = man(member);
    if (!a || a->player || a->side > 1 || (ld32(a->squad + kSquadFlags) & 0x40) || is_player(ld32(a->squad + kSquadLeader))) return 0;
    if (std::hypot(a->x - ldf(a->squad + 0x10), a->z - ldf(a->squad + 0x14)) > kLeash) return 0;
    const std::uint32_t state = state_of(member);
    const bool fighting = state == 1 || state >= 8;
    Man *b = man(ld32(member + kMemberTarget));
    if (!(fighting && b && b->side != a->side && b->side < 2 && between(*a, *b) < kContact * 2.2f && in_reach(*b))) {
        b = choose(c, *a, kContact, false);
        if (!b) return 0;
        take(*a, *b);
        set_state(member, kStateRun);
    }
    Guest g(c);
    g.arg(0, member);
    if (!g.call(here().look_at_target)) return 0;
    c.r[4].sd[0] = static_cast<std::int32_t>(member);
    return fight;
}

// ---------------------------------------------------------------- room between people
//
// The game moves everybody out of the first body they stand in, and only them: in a dense crowd out of one man into the next and back a frame later,
// which is the walking to and fro and the sliding of big battles. Here everybody's push comes from all the bodies around them, worked out from where
// everybody stands and then made at once; two who can both move share it, somebody on his way most of it and somebody who stands little, so a crowd
// that has come to rest stays at rest.
constexpr float kRoom = 100.0f, kHeight = 160.0f, kShared = 24.0f, kStill = 5.0f, kSlack = 10.0f, kMostPush = 49.0f;

struct Body {
    std::uint32_t at;
    float x, y, z, px, pz;
    bool moves, player, still;
};
std::vector<Body> g_bodies;
std::vector<std::pair<float, float>> g_big;  // horses, elephants and engines: the game's own routine sees to those
bool g_room_made = false;

bool ordinary_body(std::uint32_t at) {
    const std::uint32_t kind = ld32(at + 0x19C);
    return kind < 0x132 || kind > 0x13C;
}

void make_room() {
    g_bodies.clear(), g_big.clear();
    const std::uint32_t table = ld32(here().characters), count = std::min(ld32(here().characters + 4), kNumbers);  // horses and the like come after the people
    const std::uint32_t first = character_of(ld32(here().players)), second = two_players() ? character_of(ld32(here().players + 4)) : kNobody;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t at = table + i * here().character_size;
        if (ld8_wide(at + 0x1AE) != i || !ld8(at + 0x193)) continue;
        if (!ordinary_body(at)) {
            g_big.push_back({ldf(at), ldf(at + 8)});
            continue;
        }
        if (ld8_wide(at + 0x1AF) != kNobody) continue;  // on a horse
        const int action = static_cast<std::int16_t>(ld16(at + 0x40));
        const bool moves = !(ld32(ld32(at + 0x5C)) & 0x200) && action != 0x6D && action != 0x6E;
        g_bodies.push_back({at, ldf(at), ldf(at + 4), ldf(at + 8), 0, 0, moves, i == first || i == second, action == 0});
    }
    for (std::size_t i = 0; i < g_bodies.size(); ++i) {
        Body &a = g_bodies[i];
        if (!a.moves) continue;
        float sx = 0, sz = 0, fx = 0, fz = 0;
        int shared = 0;
        for (std::size_t j = 0; j < g_bodies.size(); ++j) {
            const Body &b = g_bodies[j];
            const float dx = a.x - b.x, dz = a.z - b.z;
            if (std::fabs(dx) >= kRoom || std::fabs(dz) >= kRoom || i == j || (a.player && !b.player) || std::fabs(a.y - b.y) > kHeight) continue;
            const float away = std::sqrt(dx * dx + dz * dz), in = kRoom - away;
            if (in <= 0) continue;
            const float ux = away > 0 ? dx / away : i < j ? 1.0f : -1.0f, uz = away > 0 ? dz / away : 0.0f;
            if (b.moves && (!b.player || a.player)) {
                const float part = !a.still ? (b.still ? 0.85f : 0.5f) * in : b.still ? 0.25f * std::max(in - kSlack, 0.0f) : 0.15f * in;
                sx += part * ux, sz += part * uz, ++shared;
            }
            else fx += std::min(in, kMostPush) * ux, fz += std::min(in, kMostPush) * uz;
        }
        if (shared > 1) sx /= static_cast<float>(shared), sz /= static_cast<float>(shared);
        if (const float s = std::hypot(sx, sz), most = a.still ? kStill : kShared; s > most) sx *= most / s, sz *= most / s;
        a.px = sx + fx, a.pz = sz + fz;
        if (const float s = std::hypot(a.px, a.pz); s > kMostPush) a.px *= kMostPush / s, a.pz *= kMostPush / s;
    }
    const auto add = [](std::uint32_t at, float by) { st32(at, std::bit_cast<std::uint32_t>(ldf(at) + by)); };
    for (const Body &a : g_bodies)
        if (std::fabs(a.px) + std::fabs(a.pz) > 1e-3f) add(a.at, a.px), add(a.at + 8, a.pz), add(a.at + 0x90, a.px), add(a.at + 0x98, a.pz);
}

// Somebody of his own side stands or fights right in front of him, close to the enemy he runs to, or farther back somebody who waits for the same one:
// three hundred people around one player stand in ranks as deep as it takes
bool held_up(const Man &a, const Man &enemy) {
    const float dx = enemy.x - a.x, dz = enemy.z - a.z, away = std::max(std::hypot(dx, dz), 1.0f);
    if (away < 130.0f || away > 1200.0f) return false;
    for (const Man &m : g_men) {
        if (m.side != a.side || m.player || &m == &a || std::fabs(m.y - a.y) > 160.0f) continue;
        const float rx = m.x - a.x, rz = m.z - a.z, along = (rx * dx + rz * dz) / away;
        if (along < 10.0f || along > 115.0f || std::fabs(rx * dz - rz * dx) / away > 45.0f) continue;
        const std::uint32_t state = state_of(m.member);
        if ((state == kStateWait || state >= 0xE) && (away <= 420.0f || goes_for(m) == &enemy)) return true;
    }
    return false;
}

}  // namespace

// The body push starts
std::uint32_t push_all(Cpu &) {
    g_room_made = limited() && part("push");
    if (g_room_made) make_room();
    return 0;
}

// s4 somebody who may be moved, s2 (in Empires s0) what kind of body: only somebody near a horse or the like still needs the game's look at everybody
std::uint32_t push_one(Cpu &c) {
    if (!g_room_made || c.r[here().body_kind].w[0]) return 0;
    const float x = ldf(c.r[20].w[0]), z = ldf(c.r[20].w[0] + 8);
    for (const auto &b : g_big)
        if (std::fabs(b.first - x) < 2500.0f && std::fabs(b.second - z) < 2500.0f) return 0;
    return here().next_body;
}

// a pair of ordinary bodies: done already
std::uint32_t push_pair(Cpu &) { return g_room_made ? here().next_pair : 0u; }

// a0 the member: he looks whether the one he goes for is still the one to fight
std::uint32_t target_kept(Cpu &c) {
    const std::uint32_t member = c.r[4].w[0], from = c.r[31].w[0];
    force::thinks(member);
    g_soldier = 0;
    if (!limited() || !part("target")) return 0;
    const auto &looks = here().looks_back;
    const auto kind = static_cast<Kind>(std::find(std::begin(looks), std::end(looks), from) - std::begin(looks));
    if (kind >= kUnknown) return 0;
    seen(ld8_wide(member + kMemberCharacter), kind);
    look_around();
    const Man *a = man(member);
    if (!a || a->player) return 0;
    g_soldier = member;
    const std::uint32_t state = state_of(member);
    if (state == kStateWait && ld16(member + kMemberTimer) <= 1 && part("rank")) {
        // his wait is over: the game has him run on, up to the back of the man in front, and with that a crowd packs tighter every time
        if (const Man *enemy = goes_for(*a); enemy && held_up(*a, *enemy)) st16(member + kMemberTimer, static_cast<std::uint16_t>(30 + (frame_count() * 5 + ld8_wide(member + kMemberCharacter) * 11) % 40));
    }
    if ((state != kStateRun && state != kStateMiddle && state != kStateWait && kind != kArcher) || (frame_count() + ld8_wide(member + kMemberCharacter)) % 6) return 0;  // in the middle of a fight, or not his turn
    const Man *now = man(ld32(member + kMemberTarget));
    const std::uint32_t enemy_squad = ld32(a->squad);
    const int before = now ? nearer(*a, *now) : 0;
    if (now && part("rank") && (kind == kFoot || kind == kOfficer) && state != kStateWait && held_up(*a, *now)) {
        // whoever has a free way to somebody else goes there; the others stand behind the front rank
        Man *b = choose(c, *a, kNearby, true);
        if (b && b != now && !held_up(*a, *b) && cost(*a, *b, enemy_squad, b->followed) < cost(*a, *now, enemy_squad, before) + 100.0f) {
            take(*a, *b), set_state(member, kStateRun);
            return 0;
        }
        set_state(member, kStateWait);
        st16(member + kMemberTimer, static_cast<std::uint16_t>(30 + (frame_count() * 5 + ld8_wide(member + kMemberCharacter) * 11) % 40));
        stand(c, member);
        return 0;
    }
    if (!now || (before < enough(*now) && (between(*a, *now) < 200.0f || state == kStateWait))) return 0;
    Man *b = choose(c, *a, kNearby, true);
    if (!b || b == now || cost(*a, *b, enemy_squad, b->followed) + 150.0f >= cost(*a, *now, enemy_squad, before)) return 0;
    take(*a, *b);
    if (kind != kArcher) set_state(member, kStateRun);
    return 0;
}

// s1 the member, s0 his squad: a new man to fight
std::uint32_t target_new(Cpu &c) {
    const std::uint32_t member = c.r[17].w[0], from = ld32(c.r[29].w[0] + 0x20);
    if (!limited() || !part("target")) return 0;
    const auto &back = here().wants_back;
    if (std::find(std::begin(back), std::end(back) - 1, from) == std::end(back) - 1 && !(from == back[4] && g_soldier == member)) return 0;
    look_around();
    const Man *a = man(member);
    Man *b = a && !a->player ? choose(c, *a, kNearby, true) : nullptr;
    if (!b) return 0;
    take(*a, *b);
    set32(c.r[16], b->member);
    return here().target_found;
}

// a0 his side, a1 where he is (at +0xC of his member record): is a player close enough to go for? Not when somebody else is the better choice
std::uint32_t player_near(Cpu &c) {
    if (!limited() || !part("target")) return 0;
    const std::uint32_t from = c.r[31].w[0];
    const auto &asked = here().player_asked;
    if (!(from >= asked[0][0] && from < asked[0][1]) && !(from >= asked[1][0] && from < asked[1][1])) return 0;
    look_around();
    const Man *a = man(c.r[5].w[0] - 0xC);
    if (!a) return 0;
    const Man *player = nullptr;
    for (const Man &m : g_men)
        if (m.player && m.side != a->side && between(*a, m) < kPlayerPull && (!player || between(*a, m) < between(*a, *player))) player = &m;
    if (!player) return 0;
    const std::uint32_t enemy_squad = ld32(a->squad);
    Man *current = goes_for(*a);
    const bool his_turn = (frame_count() + ld8_wide(a->member + kMemberCharacter)) % 6 == 0;
    if (current == player) {
        if (!his_turn) return 0;
        const float now = cost(*a, *player, enemy_squad, nearer(*a, *player));
        Man *b = nullptr;
        float least = now - 150.0f;
        for (Man &m : g_men) {
            if (m.player || m.side != player->side || std::fabs(m.y - a->y) > 250.0f || between(*a, m) > kNearby) continue;
            if (const float k = cost(*a, m, enemy_squad, m.followed); k < least && in_reach(m)) b = &m, least = k;
        }
        if (!b || wall_between(c, *a, *b)) return 0;
        take(*a, *b);
    }
    else if (!current || (his_turn && cost(*a, *player, enemy_squad, player->followed) + 150.0f < cost(*a, *current, enemy_squad, current->followed - 1))) return 0;
    set32(c.r[2], 0xFFFFFFFFu);
    return from | kReturn;
}

// s0 the member, v0 the way he steps, 0 left: his 80 frames have been set
std::uint32_t circle_starts(Cpu &c) {
    if (!limited() || !part("circle")) return 0;
    look_around();
    const std::uint32_t member = c.r[16].w[0], i = character_of(member);
    const Man *a = man(member), *enemy = man(ld32(member + kMemberTarget));
    if (!a || !enemy) return 0;
    const std::uint64_t now = frame_count();
    const auto free = [&](std::uint32_t way) {
        Man there = *a;
        return room_beside(*a, *enemy, way, 170.0f, &there.x, &there.z) && !wall_between(c, *a, there);
    };
    const bool lately = g_way[i] && now >= g_way_at[i] && now - g_way_at[i] < 600;
    const std::uint32_t first = lately ? g_way[i] : c.r[2].w[0] ? kStateRight : kStateLeft, other = kStateRight + kStateLeft - first;
    std::uint32_t way = free(first) ? first : 0;
    if (!way && !lately && free(other)) way = other;
    if (way) {
        g_way[i] = way, g_way_at[i] = now;
        set32(c.r[2], way == kStateRight ? 1 : 0);
        return 0;
    }
    if (now - g_way_at[i] > 240) g_way[i] = 0;  // hemmed in for long: either way will do the next time
    if (part("turns") && between(*a, *enemy) < 260.0f && !held_up(*a, *enemy) && strikers_on(*enemy, a) < (enemy->player ? turns_on(*enemy) : 1)) {
        set_state(member, here().state_go_in);
        return here().circle_done;
    }
    set_state(member, kStateWait);
    st16(member + kMemberTimer, static_cast<std::uint16_t>(40 + (now * 7 + i * 13) % 50));
    stand(c, member);
    return here().circle_done;
}

// a0 the member, every frame of his step: it ends where somebody stands in the way
std::uint32_t circle_goes_on(Cpu &c) {
    const std::uint32_t member = c.r[4].w[0];
    if (!limited() || !part("circle") || (frame_count() + ld8_wide(member + kMemberCharacter)) % 8) return 0;
    look_around();
    const Man *a = man(member), *enemy = man(ld32(member + kMemberTarget));
    if (a && enemy && !room_beside(*a, *enemy, state_of(member), 112.0f)) st16(member + kMemberTimer, 1);
    return 0;
}

// a0 the member, about to strike. Against a player they take turns: with fifty men around him who all get to strike, he would be down in no time
std::uint32_t strike(Cpu &c) {
    const std::uint32_t member = c.r[4].w[0], from = c.r[31].w[0], enemy = ld32(member + kMemberTarget);
    if (!limited() || !part("turns") || from < here().strikes[0] || from >= here().strikes[1] || !is_player(enemy)) return 0;
    look_around();
    const Man *a = man(member), *player = man(enemy);
    if (!a || !player) return 0;
    static std::uint64_t started[2] = {};
    std::uint64_t &last = started[enemy == ld32(here().players) ? 0 : 1];
    const std::uint64_t now = frame_count();
    int striking = 0;
    const int turns = turns_on(*player);
    for (const Man &m : g_men)
        if (&m != a && ld32(m.member + kMemberTarget) == enemy && static_cast<std::int16_t>(ld16(m.at + 0x40)) >= 0x96 && between(m, *player) < 300.0f) ++striking;
    if (striking < turns && (now < last || now - last >= kNextStrike * kStrikers / turns)) {
        last = now;
        return 0;
    }
    set_state(member, kStateWait);
    st16(member + kMemberTimer, static_cast<std::uint16_t>(20 + (now * 5 + ld8_wide(member + kMemberCharacter) * 11) % 40));
    stand(c, member);
    return from | kReturn;
}

// v0 the squad's order
std::uint32_t contact_soldier(Cpu &c) { return contact(c, c.r[17].w[0], c.r[2].w[0], here().soldier_fights, kFoot); }
std::uint32_t contact_line(Cpu &c) { return contact(c, c.r[17].w[0], c.r[2].w[0], here().line_fights, kLine); }
std::uint32_t contact_other(Cpu &c) { return contact(c, c.r[here().other_member].w[0], c.r[2].w[0], here().other_fights, kOfficer); }

// Whoever falls costs their commander morale, on the field and in the fights the game only reckons far away: 2 points for a soldier, 4 for the
// leader of an ordinary squad, 16 for an officer. Morale in turn decides how much damage his squads do far away. A squad of 20 would cost him
// 42 points instead of the 10 or 12 of the original's, so the side with the worse start would collapse four times as fast. An ordinary squad
// costs what it does in the original, however many people it has.
namespace {
struct { unsigned field[2] = {}, far[2] = {}; } g_fallen;  // for the reports
float g_morale_owed[2][16] = {};                            // less than a point so far, for each commander
}  // namespace

// a0 the squad, a1 what is added to the morale of its commander, ra who asks
std::uint32_t morale_changes(Cpu &c) {
    const std::uint32_t squad = c.r[4].w[0];
    const int lost = -static_cast<int>(c.r[5].w[0]);
    if (lost <= 0 || !is_squad(squad)) return 0;
    const std::uint32_t side = ld8(squad + 0x4E) & 1, number = ld8(squad + 0x4F), commander = ld8(squad + 0x55) & 15;
    (c.r[31].w[0] >= 0x1E0000 ? g_fallen.field : g_fallen.far)[side] += lost == 16 ? 1u : static_cast<unsigned>(lost) / 2;
    if (settings().squad <= 0 || lost == 16 || !part("morale")) return 0;
    const std::uint32_t plan = ld32(here().squad_plans + side * 4) + ld8(ld32(here().squad_kinds + side * 4) + number * 16) * 12;
    const int people = ld8(plan + 6), type = ld8(plan + 7), group = ld8(plan + 8);
    if ((type != 6 && type != 7) || group < 1 || group > 3 || people < 2 || people > 5) return 0;  // as for the squad size itself
    float &owed = g_morale_owed[side][commander];
    owed += static_cast<float>(lost) * static_cast<float>(people + 1) / static_cast<float>(settings().squad + 1);
    const int now = static_cast<int>(owed);
    owed -= static_cast<float>(now);
    c.r[5].sd[0] = -now;
    return 0;
}

std::string morale_report() {
    std::string s = "morale";
    for (std::uint32_t side = 0; side < 2; ++side) {
        for (std::uint32_t k = 0; k < 10; ++k)
            if (const int m = static_cast<std::int16_t>(ld16(here().morale + side * here().morale_side + k * here().morale_commander))) s += ' ' + std::to_string(m);
        if (!side) s += " /";
    }
    return s + ", fallen near " + std::to_string(g_fallen.field[0]) + '/' + std::to_string(g_fallen.field[1]) + ", far away " + std::to_string(g_fallen.far[0]) + '/' +
           std::to_string(g_fallen.far[1]);
}

// SOUND DISTANCE. The games hear nothing that is farther than 4,000 (Empires 3,000) from the player, everything closer than 700 is as loud as can be, and between them it gets quieter
// (0x1979E0, Empires 0x192290 and 0x309000). So what is farther than 700 is moved towards him along the line between them, that far that n times the distance sounds as the distance did.
// Not in scenes of the story, and not the sounds that have no distance there: the player's own (banks 0, 2, 4, 9, 11 to 14), the menus' and the officers' words (7, 8).
constexpr std::uint32_t kMovedPlace = 0x51B1000;  // behind the bits of the effects (kMoreHits)
std::uint64_t g_brought = 0;
bool has_distance(std::uint32_t bank) { return bank < 16 && !(0x7B95u >> bank & 1); }
struct Vec3 { float x, y, z; };
void bring_nearer(Cpu &c) {
    const float n = static_cast<float>(std::clamp(settings().reach, 1, kMostReach)), away = std::sqrt(g_away);
    if (n <= 1 || scene_runs() || g_away >= kNobodyThere || away <= kClose || !has_distance(c.r[4].w[0])) return;
    const std::uint32_t at = c.r[7].w[0];
    const float to = kClose + (away - kClose) / n, part = to / away;
    Vec3 me{};
    float least = kNobodyThere;
    for (std::uint32_t i = 0; i < (two_players() ? 2u : 1u); ++i) {
        const std::uint32_t member = ld32(here().players + i * 4);
        if (member < members() || member >= members() + people() * here().member_size) continue;
        const std::uint32_t e = ld32(here().characters) + ld8_wide(member + 9) * here().character_size;
        const Vec3 p{ldf(e), ldf(e + 4), ldf(e + 8)};
        if (const float d = (p.x - ldf(at)) * (p.x - ldf(at)) + (p.z - ldf(at + 8)) * (p.z - ldf(at + 8)); d < least) least = d, me = p;
    }
    const auto put = [](std::uint32_t a, float v) { st32(a, std::bit_cast<std::uint32_t>(v)); };
    put(kMovedPlace, me.x + (ldf(at) - me.x) * part), put(kMovedPlace + 4, me.y + (ldf(at + 4) - me.y) * part), put(kMovedPlace + 8, me.z + (ldf(at + 8) - me.z) * part);
    st32(kMovedPlace + 12, ld32(at + 12));
    c.r[7].sd[0] = static_cast<std::int32_t>(kMovedPlace);
    g_away = to * to;
    if (++g_brought == 1) std::fprintf(stderr, "[sound] SOUND DISTANCE %.0fx: the first sound brought nearer, from %.0f to %.0f\n", static_cast<double>(n), static_cast<double>(away), static_cast<double>(to));
}

// a0 the bank, a1 the sound, a2 its pitch, a3 where: a sound in the battle; the game drops it when it is too far away, or goes on to the next hook
std::uint32_t sound_at(Cpu &c) {
    if (std::FILE *f = sound_log())
        std::fprintf(f, "%llu at %d %d %d %.0f %.0f %x flags %x away %.0f\n", static_cast<unsigned long long>(frame_count()), c.r[4].w[0], c.r[5].w[0], c.r[6].w[0] & 0xFF,
                     static_cast<double>(ldf(c.r[7].w[0])), static_cast<double>(ldf(c.r[7].w[0] + 8)), c.r[31].w[0], ld32(here().flags), static_cast<double>(std::sqrt(from_player(c.r[7].w[0]))));
    if (limited() || settings().reach > 1) g_away = from_player(c.r[7].w[0]), bring_nearer(c);
    return 0;
}

// a0 the bank, a1 the sound, a2 the volume, a3 the direction, t0 the pitch
std::uint32_t sound(Cpu &c) {
    if (std::FILE *f = sound_log())
        std::fprintf(f, "%llu play %d %d %d %d %d %x %u %.0f\n", static_cast<unsigned long long>(frame_count()), c.r[4].w[0], c.r[5].w[0], c.r[6].w[0] & 0xFF, c.r[7].w[0] & 0xFF,
                     c.r[8].w[0] & 0xFF, c.r[31].w[0], ld32(here().sound_queued), static_cast<double>(std::sqrt(g_away)));
    // only the ones with a place in the battle; banks 7 and 8 (the menus' and the officers' words) stay the game's business
    const std::uint32_t bank = c.r[4].w[0];
    const std::uint32_t from = c.r[31].w[0];
    if ((from != here().sound_back[0] && from != here().sound_back[1]) || !(limited() || settings().reach > 1) || bank == 7 || bank == 8) return 0;
    if (scene_runs() || g_away >= kNobodyThere) return 0;
    g_wanted.push_back({bank, c.r[5].w[0], c.r[6].w[0], c.r[7].w[0], c.r[8].w[0] & 0xFFu, from == here().sound_back[0] ? 0 : 1, g_away});
    return from | kReturn;
}

// the queue goes to the sound driver
// s0 the soldiers that are there, before it becomes the noise and what the music loses. The game's own counters are a byte for each side: a side of 300 counts as 44.
std::uint32_t noise(Cpu &c) {
    if (running() == Game::Empires ? people() <= kOriginalRoom : ld32(kSoldierRoom + (two_players() ? 0 : 4)) <= kOriginalRoom) return 0;
    std::uint32_t there = c.r[16].w[0], records = 0;
    for (std::uint32_t i = 0; i < people(); ++i) {
        const std::uint32_t member = members() + i * here().member_size, squad = ld32(member);
        records += i != kNobody && ld8_wide(member + 9) == i && is_squad(squad);
    }
    while (records > there + 128) there += 256;
    look_around();
    std::uint32_t near_by = 0;
    for (const Man &m : g_men) near_by += from_player(m.at) < kHearing * kHearing;
    const std::uint32_t level = near_by <= kPlainNoise ? near_by : std::min(kPlainNoise + (near_by - kPlainNoise) / kMorePeople, kLoudest);
    if (static_cast<std::int32_t>(ld32(here().crowd_noise)) > 0x7F) st32(here().crowd_noise, level);  // a state of a build before this rule
    if (std::FILE *f = sound_log(); f && frame_count() % 60 == 0)
        std::fprintf(f, "%llu crowd %u (%u near) noise %u\n", static_cast<unsigned long long>(frame_count()), there, near_by, level);
    c.r[16].sd[0] = static_cast<std::int32_t>(level);
    return 0;
}

// The same in Empires, where a battle has its scene when two meet (0x182440)
void scenes_empires(const Cpu &c, const char *spec) {
    unsigned long long at = 0;
    unsigned scene = 0, side = 0, squad = 0;
    if (!spec || std::sscanf(spec, "%llu:%u:%u:%u", &at, &scene, &side, &squad) != 4 || at != frame_count()) return;
    Guest g(c);
    const auto ask = [&](std::uint32_t function, std::uint32_t a, std::uint32_t b = 0) { return g.arg(0, a), g.arg(1, b), g.call(function); };
    const std::uint32_t mine = ask(0x145040, 0), my_side = ask(0x145060, 0), me = ask(0x1799B0, my_side, mine), other = ask(0x1799B0, side, squad), body = ld32(0x3C7E48) + other * 0x240;
    const std::uint32_t to = g.scratch, said[12] = {scene, mine, me, side, squad, other, static_cast<std::uint32_t>(static_cast<std::int32_t>(std::bit_cast<float>(ld32(body)))), static_cast<std::uint32_t>(static_cast<std::int32_t>(std::bit_cast<float>(ld32(body + 8)))), 0, 0, 0, 0};
    for (std::uint32_t i = 0; i < 12; ++i) st32(to + i * 4, said[i]);
    std::fprintf(stderr, "[scene] asked for: player's squad %u, person %u; side %u squad %u, person %u, record %u\n", mine, me, side, squad, other, ld32(body + 0x19C));
    g.arg(0, to), g.arg(1, 1), g.arg(2, 1), g.call(0x2087B0);
    ask(0x221940, 0, squad);  // whom the duel is with, if the player takes it (the game's own event says so too)
}

// For tests: DW4_SCENE=<frame>:<scene>:<side>:<officer>[,...] asks for a scene of the stage at that frame, as its script does (Xtreme Legends' command 5). The log
// of the sounds says which scene runs: its record is the number and 3, whose it is, and the two people in it.
void scenes(const Cpu &c) {
    static const char *spec = std::getenv("DW4_SCENE");
    if (running() == Game::Empires) return scenes_empires(c, spec);
    if (running() != Game::Xl) return;
    static bool was = false;
    const bool is = scene_runs();
    if (std::FILE *f = sound_log(); f && is != was) {
        std::fprintf(f, "%llu scene %s", static_cast<unsigned long long>(frame_count()), is ? "begins" : "ends");
        for (std::uint32_t i = 0; i < 14; ++i) std::fprintf(f, " %u", ld8_wide(0x5783B0 + i));
        std::fprintf(f, "\n");
    }
    was = is;
    for (const char *p = spec; p && *p; p = std::strchr(p, ',') ? std::strchr(p, ',') + 1 : nullptr) {
        unsigned long long at = 0;
        unsigned scene = 0, side = 0, officer = 0;
        if (std::sscanf(p, "%llu:%u:%u:%u", &at, &scene, &side, &officer) != 4 || at != frame_count()) continue;
        Guest g(c);
        st16(g.scratch, static_cast<std::uint16_t>(scene)), st16(g.scratch + 2, static_cast<std::uint16_t>(side)), st16(g.scratch + 4, static_cast<std::uint16_t>(officer));
        g.arg(0, g.scratch);
        if (scene == 97) {  // he offers the player a duel (command 7), and may
            g.arg(0, side), g.arg(1, officer);
            const std::uint32_t may = g.call(0x15A920) + 0x5C;
            st32(may, ld32(may) | 1), g.arg(0, g.scratch);
        }
        if (scene == 97) st16(g.scratch, static_cast<std::uint16_t>(side)), st16(g.scratch + 2, static_cast<std::uint16_t>(officer));
        if (scene != 98 && scene != 99) {
            g.call(scene == 97 ? 0x186F40 : 0x187290);
            continue;
        }
        // 98, 99: the two scenes every battle has, 1 and 2, with the first player and him
        const std::uint8_t asked[4] = {0, static_cast<std::uint8_t>(scene - 97), static_cast<std::uint8_t>(side), static_cast<std::uint8_t>(officer)};
        for (std::uint32_t i = 0; i < 4; ++i) st8(g.scratch + i, asked[i]);
        g.arg(0, g.scratch), g.call(0x1A23C0);
    }
}

std::uint32_t sounds_sent(Cpu &c) {
    scenes(c);
    play_wanted(c);
    if (std::FILE *f = sound_log()) if (const std::uint32_t n = ld32(here().sound_queued)) std::fprintf(f, "%llu send %u %llu %llu\n", static_cast<unsigned long long>(frame_count()), n, static_cast<unsigned long long>(g_kept), static_cast<unsigned long long>(g_dropped));
    return 0;
}

// ---------------------------------------------------------------- whom an effect has hit
// An arrow, a blast or a wave (0xA0 bytes, two pools of 64 and a counter each) hits everybody once: from +0x80 on it has a bit for each person, 256 of them, and
// ends there. With more people than that the bits of the others went into the next effect's place, or behind the last one into the counter, and the game then wrote
// all over its memory (2026-12-25: wild colours, bodies in pieces, seconds for a picture). Whoever comes behind the 256th has his bits here.
constexpr std::uint32_t kHitRoom = 256, kMoreHits = 0x51B0000, kMoreBytes = 32, kEffectSize = 0xA0, kEffects = 64, kPoolSize = kEffects * kEffectSize + 16;

std::uint32_t hits_of(std::uint32_t effect) {
    const std::uint32_t off = effect - here().effects, pool = off / kPoolSize, place = off % kPoolSize / kEffectSize;
    return pool < 2 && place < kEffects ? kMoreHits + (pool * kEffects + place) * kMoreBytes : 0;
}

// Has he (s2) been hit by this one (s4)? The game's own test is left out for him, which would look into the next effect
std::uint32_t was_hit(Cpu &c) {
    const std::uint32_t who = c.r[18].w[0] - kHitRoom, hits = hits_of(c.r[20].w[0]);
    if (who >= kMoreBytes * 8) return 0;
    const bool there = hits && ld32(hits + who / 32 * 4) >> who % 32 & 1;
    return there ? here().hit_before : here().hit_first;
}
std::uint32_t is_hit(Cpu &c) {
    const std::uint32_t who = c.r[18].w[0] - kHitRoom, hits = hits_of(c.r[20].w[0]);
    if (who >= kMoreBytes * 8) return 0;
    if (hits) st32(hits + who / 32 * 4, ld32(hits + who / 32 * 4) | 1u << who % 32);
    return here().hit_noted;
}
// A new effect has hit nobody
std::uint32_t none_hit(Cpu &c) {
    if (const std::uint32_t hits = hits_of(c.r[20].w[0])) for (std::uint32_t i = 0; i < kMoreBytes; i += 4) st32(hits + i, 0);
    return 0;
}

void every_frame() {
    allow_sounds();
    trace_frame();
}

}  // namespace dw4ce::crowd
