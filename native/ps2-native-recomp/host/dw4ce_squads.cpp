// Dynasty Warriors 4 Complete Edition: which squads have their soldiers on the field, and where those stand when they appear (see dw4ce.cpp for
// how hooks work).
//
// The game makes a squad's people when it comes within 5,000 units of the player and there is room for them, and takes them away beyond that. All
// of them appear on one spot and walk apart, which the original hides: five people, far off. Twenty of them are seen to burst out of one another.
// Here everybody appears where his place in the formation is.
//
// With raised levels there is never room for every squad in reach, so somebody has to choose. The owner's patch gave the room to the nearest ones
// but counted those behind the player as 2.5 times as far away: they went, and came back in front of him, 1,400 units away, when he turned round;
// others were made and taken away again within half a second. Here the squads are put in order once a frame, and whoever is there already stays
// unless somebody else is clearly nearer.
//
// DW4_SQUADS_OFF=place,range leaves a part of this to the game, to compare. DW4_SQUAD_LOG=<file> writes every squad that comes and goes.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace dw4ce::squads {

using namespace ps2;

namespace {

constexpr std::uint32_t kSquadFlags = 0x5C, kSquadPeople = 0x50, kSquadSide = 0x4E;
constexpr std::uint32_t kLoaded = 1;  // of the flags: its people are there

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }

bool part(const char *name) {
    static const std::string off = [] { const char *v = std::getenv("DW4_SQUADS_OFF"); return std::string(v ? v : ""); }();
    return off.empty() || off.find(name) == std::string::npos;
}
bool raised() { return settings().troops > 24 || settings().squad > 0 || settings().troop_view > 1; }

std::FILE *log() {
    static std::FILE *file = [] { const char *name = std::getenv("DW4_SQUAD_LOG"); return name ? std::fopen(name, "w") : nullptr; }();
    return file;
}

// ---------------------------------------------------------------- which squads are there

struct Squad {
    std::uint64_t asked = 0, made = 0;  // the last frame the game wanted to make its people, and the frame it had them first
    std::uint64_t waits = 0;            // since when the game has asked at every frame, and how far away it was then (for the log)
    float waits_at = 0;
    float away = 0;                     // from the nearest player
    bool loaded = false, chosen = false, within = false;
};
std::array<Squad, kSquadCount> g_squads;
std::uint64_t g_ordered_at = 0;

constexpr float kReach = 5000.0f, kReachTwo = 3000.0f;  // the original's, for one player and for two
constexpr float kLonger = 1.1f;                          // people stay a little farther than they are made
constexpr float kStays = 0.75f, kSeen = 0.8f;            // how much nearer somebody who is there counts, and once more when he may be in the picture
constexpr std::uint64_t kSettle = 300;                   // frames a new squad stays, while it is within reach and nobody close to a player needs the room
constexpr float kClose = 2500.0f;                        // so near nobody is ever taken away for somebody farther off
constexpr float kNear = 4000.0f, kBehind = 0.5f;         // beyond this distance squads behind the player count as farther away, up to this much

// Once a frame: the order of all squads that are there or want to be, and who gets the room
void order(std::uint64_t now) {
    if (now == g_ordered_at) return;
    if (now < g_ordered_at || now > g_ordered_at + 600) g_squads = {};  // another state, or another battle
    g_ordered_at = now;
    const bool two = two_players();
    const std::uint32_t table = ld32(here().characters), count = people();
    std::array<std::array<float, 2>, 2> players{};
    int player_count = 0;
    for (int i = 0; i < (two ? 2 : 1); ++i)
        if (const std::uint32_t k = character_of(ld32(here().players + static_cast<std::uint32_t>(i) * 4)); k != kNobody)
            players[player_count++] = {ldf(table + k * here().character_size), ldf(table + k * here().character_size + 8)};
    if (!player_count) return;
    const auto away = [&](float x, float z) {
        float least = 1e9f;
        for (int i = 0; i < player_count; ++i) least = std::min(least, std::hypot(x - players[i][0], z - players[i][1]));
        return least;
    };
    // where a squad is: its own place, and where each of its people is
    for (std::uint32_t i = 0; i < kSquadCount; ++i) {
        const std::uint32_t s = here().squads + i * kSquadSize;
        Squad &q = g_squads[i];
        q.loaded = ld32(s + kSquadFlags) & kLoaded;
        q.away = away(ldf(s + 0x10), ldf(s + 0x14));
        if (!q.loaded) q.made = 0;
        else if (!q.made) q.made = now;
    }
    std::array<std::uint16_t, kSquadCount> there{};
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t member = members() + i * here().member_size, squad = ld32(member), e = table + i * here().character_size;
        if (i == kNobody || ld8_wide(member + 9) != i || squad < here().squads || squad >= here().squads + kSquadCount * kSquadSize) continue;
        Squad &q = g_squads[(squad - here().squads) / kSquadSize];
        q.away = std::min(q.away, away(ldf(e), ldf(e + 8)));
        ++there[(squad - here().squads) / kSquadSize];
    }
    // A squad that counts as being there but has nobody: builds before this rule marked squads for which no person was left, and battles saved with
    // them have such squads for good (the game puts them where the player is and never makes their people). It goes back to the map.
    for (std::uint32_t i = 0; i < kSquadCount; ++i)
        if (Squad &q = g_squads[i]; q.loaded && !there[i]) {
            const std::uint32_t at = here().squads + i * kSquadSize + kSquadFlags;
            st32(at, ld32(at) & ~kLoaded);
            q.loaded = false, q.made = 0;
            if (std::FILE *f = log()) std::fprintf(f, "# %llu nobody in %u, %.0f away\n", static_cast<unsigned long long>(now), i, static_cast<double>(q.away));
        }
    const float reach = (two ? kReachTwo : kReach) * static_cast<float>(settings().troop_view);
    const float ahead_x = ldf(here().ahead_x), ahead_z = ldf(here().ahead_z), ahead = std::max(std::hypot(ahead_x, ahead_z), 1e-3f);
    struct Place {
        float at;
        std::uint32_t i;
    };
    static std::vector<Place> places;
    places.clear();
    for (std::uint32_t i = 0; i < kSquadCount; ++i) {
        Squad &q = g_squads[i];
        q.chosen = false;
        q.within = q.away < reach * (q.loaded ? kLonger : 1.0f);
        if (!q.within || (!q.loaded && (!q.asked || now - q.asked > 60))) continue;
        float at = q.away;
        const std::uint32_t s = here().squads + i * kSquadSize;
        if (!two) {
            const float dx = ldf(s + 0x10) - players[0][0], dz = ldf(s + 0x14) - players[0][1], far = std::max(std::hypot(dx, dz), 1.0f);
            const float facing = (dx * ahead_x + dz * ahead_z) / (far * ahead);  // 1 ahead, -1 behind
            at *= 1.0f + kBehind * 0.5f * (1.0f - facing) * std::clamp((q.away - kNear) / kNear, 0.0f, 1.0f);
            if (q.loaded && facing > 0.7f) at *= kSeen;
        }
        if (q.loaded) at = q.away < kClose ? 0.01f * q.away : now - q.made < kSettle ? 0.01f * (kClose + at) : at * kStays;
        places.push_back({at, i});
    }
    std::sort(places.begin(), places.end(), [](const Place &a, const Place &b) { return a.at != b.at ? a.at < b.at : a.i < b.i; });
    const std::uint32_t side_room = people_room(two, false), room = people_room(two, true);
    std::uint32_t all = 0, side[2] = {};
    for (const Place &p : places) {
        const std::uint32_t s = here().squads + p.i * kSquadSize, n = ld8(s + kSquadPeople);
        std::uint32_t &mine = side[ld8(s + kSquadSide) & 1];
        if (all + n >= room || mine + n >= side_room) continue;
        all += n, mine += n;
        g_squads[p.i].chosen = true;
    }
    if (std::FILE *f = log())
        for (const Place &p : places)
            if (const Squad &q = g_squads[p.i]; q.loaded && !q.chosen && q.away < 2500) {
                std::fprintf(f, "# %llu room %u side %u:", static_cast<unsigned long long>(now), room, side_room);
                for (const Place &o : places)
                    if (const Squad &t = g_squads[o.i]; t.chosen || &t == &q)
                        std::fprintf(f, " %u/%u(%.0f as %.0f, %u%s)", o.i, ld8(here().squads + o.i * kSquadSize + kSquadSide), static_cast<double>(t.away), static_cast<double>(o.at), ld8(here().squads + o.i * kSquadSize + kSquadPeople), t.loaded ? "" : " new");
                std::fprintf(f, "\n");
                break;
            }
}

Squad *squad_at(std::uint32_t squad) {
    return is_squad(squad) && (squad - here().squads) % kSquadSize == 0 ? &g_squads[(squad - here().squads) / kSquadSize] : nullptr;
}

// Whether so many people can be made right now. The game marks the squad as being there before it looks, and one that then gets nobody stays empty.
// Who was sent away in this frame has not given his place back yet; the squad comes a frame later.
bool places_free(std::uint32_t wanted) {
    std::uint32_t found = 0;
    for (std::uint32_t node = ld32(here().free_members); node != here().free_members && node && found < wanted && found < 512; node = ld32(node)) ++found;
    return found >= wanted;
}

// ---------------------------------------------------------------- where somebody appears

constexpr float kApart = 95.0f;      // from everybody else (dw4ce_crowd.cpp keeps people 100 apart)
constexpr float kSameLevel = 160.0f;  // higher or lower than the squad's own place is another floor, a cliff or a wall

float ground(const Cpu &c, float x, float z) {
    Guest g(c);
    st32(g.scratch, std::bit_cast<std::uint32_t>(x)), st32(g.scratch + 4, 0xC60CA000u), st32(g.scratch + 8, std::bit_cast<std::uint32_t>(z));  // from high up, as at 0x1EB670
    g.arg(0, g.scratch);
    g.call(here().ground_at);
    return g.result();
}

}  // namespace

// s0 a squad whose people are there: may they go because they are too far away?
std::uint32_t kept(Cpu &c) {
    if (!raised() || !part("range")) return 0;
    const std::uint64_t now = frame_count();
    order(now);
    const Squad *q = squad_at(c.r[16].w[0]);
    if (!q) return 0;
    if (q->chosen) {
        c.r[2].d[0] = 0;
        return here().squad_stays;
    }
    if (std::FILE *f = log())
        std::fprintf(f, "%llu gone %u %.0f %s after %llu\n", static_cast<unsigned long long>(now), (c.r[16].w[0] - here().squads) / kSquadSize, static_cast<double>(q->away), q->within ? "no room" : "too far",
                     static_cast<unsigned long long>(now - q->made));
    return here().squad_goes;
}

// s2 a squad that is on the map only: should its people be made?
std::uint32_t wanted(Cpu &c) {
    if (!raised() || !part("range")) return 0;
    const std::uint64_t now = frame_count();
    Squad *q = squad_at(c.r[18].w[0]);
    if (!q) return 0;
    const bool first = !q->asked || now - q->asked > 2;
    q->asked = now;
    order(now);
    if (first) q->waits = now, q->waits_at = q->away;
    c.r[2].d[0] = q->chosen && !q->loaded && places_free(ld8(c.r[18].w[0] + kSquadPeople)) ? 1 : 0;
    return here().squad_asked;
}
// and again after its place was moved out of something
std::uint32_t wanted_again(Cpu &c) {
    if (!raised() || !part("range") || !squad_at(c.r[18].w[0])) return 0;
    c.r[2].d[0] = 1;
    return here().squad_asked_again;
}

// Somebody (s2, in Empires s1) of the squad s4 who has just been made, on the squad's own spot: he goes to his place in the formation, or as near to it as there is room
std::uint32_t placed(Cpu &c) {
    if (!raised() || !part("place")) return 0;
    const std::uint32_t member = c.r[here().placed_member].w[0], squad = c.r[20].w[0], table = ld32(here().characters);
    const std::uint32_t own = ld8_wide(member + 9);
    const float x = ldf(squad + 0x10), z = ldf(squad + 0x14);
    {
        Guest g(c);
        g.arg(0, member);
        g.call(here().goal_of);  // the game works out where he belongs
    }
    const float gx = ldf(member + 0x1C), gz = ldf(member + 0x20);
    if (!(std::hypot(gx - x, gz - z) < 1500.0f)) return 0;
    static std::vector<std::array<float, 2>> others;
    others.clear();
    for (std::uint32_t i = 0, n = people(); i < n; ++i) {
        const std::uint32_t e = table + i * here().character_size;
        if (i == own || ld8_wide(e + 0x1AE) != i || !ld8(e + 0x193)) continue;
        const float ox = ldf(e), oz = ldf(e + 8);
        if (std::fabs(ox - x) < 2000.0f && std::fabs(oz - z) < 2000.0f) others.push_back({ox, oz});
    }
    const float level = ground(c, x, z);
    const auto fits = [&](float px, float pz) {
        for (const auto &o : others)
            if (std::hypot(o[0] - px, o[1] - pz) < kApart) return false;
        return std::fabs(ground(c, px, pz) - level) < kSameLevel && !wall_between(c, x, z, px, pz);
    };
    const auto around = [&](float cx, float cz, float *px, float *pz) {
        for (const auto &[radius, steps] : {std::pair{0.0f, 1}, {105.0f, 6}, {210.0f, 12}, {315.0f, 18}})
            for (int k = 0; k < steps; ++k) {
                const float turn = 6.2831853f * static_cast<float>(k) / static_cast<float>(steps);
                *px = cx + radius * std::sin(turn), *pz = cz + radius * std::cos(turn);
                if (fits(*px, *pz)) return true;
            }
        return false;
    };
    float px = 0, pz = 0;
    if (!around(gx, gz, &px, &pz) && !around(x, z, &px, &pz)) return 0;
    Guest g(c);
    st32(g.scratch, std::bit_cast<std::uint32_t>(px)), st32(g.scratch + 4, std::bit_cast<std::uint32_t>(pz));
    g.arg(0, member), g.arg(1, g.scratch);
    g.call(here().put_at);  // puts him there, on the ground
    return 0;
}

// s4 the squad: everybody has been made
std::uint32_t made(Cpu &c) {
    if (std::FILE *f = log())
        if (Squad *q = squad_at(c.r[20].w[0])) {
            if (!raised()) {  // for a comparison with the original levels
                const std::uint32_t table = ld32(here().characters);
                q->away = 1e9f;
                for (std::uint32_t i = 0; i < ((two_players()) ? 2u : 1u); ++i)
                    if (const std::uint32_t k = character_of(ld32(here().players + i * 4)); k != kNobody)
                        q->away = std::min(q->away, std::hypot(ldf(c.r[20].w[0] + 0x10) - ldf(table + k * here().character_size), ldf(c.r[20].w[0] + 0x14) - ldf(table + k * here().character_size + 8)));
            }
            std::fprintf(f, "%llu made %u %.0f people %u side %u wanted for %llu since %.0f\n", static_cast<unsigned long long>(frame_count()), (c.r[20].w[0] - here().squads) / kSquadSize, static_cast<double>(q->away),
                         ld8(c.r[20].w[0] + kSquadPeople), ld8(c.r[20].w[0] + kSquadSide), static_cast<unsigned long long>(frame_count() - q->waits), static_cast<double>(q->waits_at));
        }
    return 0;
}

void forget() { g_squads = {}, g_ordered_at = 0; }

}  // namespace dw4ce::squads
