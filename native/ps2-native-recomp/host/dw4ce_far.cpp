// Dynasty Warriors 4 Complete Edition: soldiers far away cost less (see dw4ce.cpp for how hooks work).
//
// The game works out the whole skeleton of everybody it draws (some 50 bones) at every frame, near or far. With hundreds of people that is
// half of the game's own time. Here the pose of a man far away is worked out at every second, third or fourth frame only. In between, his bones
// move and turn along with him as one piece, so he does not stutter across the field; only the swing of his arms and legs has fewer steps.
//
// A drawing record (0x40 bytes, drawing_records()): +0 and +4 his places in the two players' lists of models, +0x10 his bones, +0x1E how many,
// +0x28 his character, +0x2C and +0x2D whether the matrices of even and odd frames are there, +0x2F the kind of model (0: a person).
// A bone (0x90 bytes): +0x80 and +0x84 its world matrix in even and odd frames. A place in a list: +0x396 how far away, in steps of 64, 0: not seen.
//
// Several processors: the poses are worked out by the helping threads (dw4ce_crew.hpp) before the game's own loop over them begins; the loop
// then finds them done. The routine for one person reads and writes only what belongs to him, apart from tables nobody writes. A rider and his
// horse hang together and are one job. The players, and whoever hangs on something else, stay with the loop. The cycles a pose costs are
// taken from the main processor when the loop comes to it, as if it had been worked out there: the game's clock does not notice.
//
// Tests: DW4_CREW=0 no helpers, DW4_CREW_CHECK=<frame> tells what each pose writes outside its own memory. DW4_FAR=0 switches it off, DW4_FAR=all does it for everybody but the players, DW4_FAR=none works out nobody's pose but the players' and riders' (what the poses cost); DW4_ANIMATION=<animation_detail>; DW4_COUNT prints how many there are.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_crew.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/side.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace dw4ce::far_people {

using namespace ps2;

namespace {

constexpr std::uint32_t kParity = 0x70003FF0, kViewSize = 36;
constexpr std::size_t kMost = 512;

struct Pose {
    std::uint32_t owner = 255;
    bool there = false;
    bool hidden = false;  // behind a wall at the last frame (dw4ce_hidden.cpp)
    float at[16] = {};  // where the man stood at the last frame (the matrix at +0xC0 of his character)
};
std::array<Pose, kMost> g_poses;
std::uint32_t g_turn = 0;       // counts the frames in which poses are worked out
thread_local std::uint32_t t_carried = ~0u;  // the record whose bones only move along this time
std::atomic<std::uint32_t> g_full{0}, g_kept{0};
std::array<std::atomic<std::uint32_t>, 5> g_steps{};
void count(std::atomic<std::uint32_t> &n) {
    static const bool on = std::getenv("DW4_COUNT") != nullptr;
    if (on) n.fetch_add(1, std::memory_order_relaxed);
}

int mode() {
    static const int m = [] { const char *v = std::getenv("DW4_FAR"); return !v ? 1 : *v == 'a' ? 2 : *v == 'n' ? 3 : std::atoi(v) != 0 ? 1 : 0; }();
    return m;
}

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }

struct Matrix { float m[4][4]; };
Matrix load(std::uint32_t at) { Matrix x; std::memcpy(&x, g_ram + at, sizeof x); return x; }
void store(std::uint32_t at, const Matrix &x) { std::memcpy(g_ram + at, &x, sizeof x); }

// ANIMATION DETAIL. How large somebody looks decides, not how far he is from the end of the view: his distance, longer with a wide field of view, shorter with a high
// resolution (by its root: twice the lines do not make a step twice as easy to see). Medium, low and lowest: from where on his pose is worked out at every second, third, fourth and sixth frame.
// His height in the picture is about 146,000 lines (of 448) divided by this, so 2,600 is an eighth of the picture
constexpr float kFrom[3][4] = {{2600, 5200, 9000, 1e9f}, {1700, 3200, 5200, 9000}, {1000, 2000, 3200, 6000}};
constexpr std::uint32_t kEvery[4] = {2, 3, 4, 6};
constexpr float kNearPlayer = 800;              // whoever is this close to a player may strike him or be struck: in every frame
constexpr std::uint32_t kFirstAttack = 150;     // (+0x40, his move) whoever strikes as well, however far: his weapon's way from picture to picture decides whom he hits. Without this rule 65 men fell in 20 seconds of one large battle at the lowest step, 156 at the usual one; with it 119 to 188
constexpr std::uint32_t kFirstWithoutName = 0x132;  // (+0x19C of a character) officers with a name keep their steps twice as far
constexpr std::uint32_t kHeld = 0x10 | 0xE20 | 0x8;  // of the battle's flags: a scene, or nobody plays just now

float g_looks = 1;                              // what a distance is multiplied with in this frame
float g_players[2][2];                          // x and z
std::uint32_t g_players_there = 0;
int g_detail = 0;                               // the setting, 0 in scenes

void look_at_setting() {
    const Settings &s = settings();
    g_detail = s.animation && !(ld32(here().flags) & kHeld) ? s.animation : 0;
    if (!g_detail) return;
    g_looks = std::tan(static_cast<float>(s.fov) * 0.00872665f) / 0.41421356f * std::sqrt(2.0f / static_cast<float>(std::max<std::uint32_t>(video_scale(), 1)));
    g_players_there = two_players() ? 2 : 1;
    for (std::uint32_t i = 0; i < g_players_there; ++i) {
        const std::uint32_t who = character_of(ld32(here().players + i * 4)), man = character(who < kMost ? who : i);
        g_players[i][0] = ldf(man), g_players[i][1] = ldf(man + 8);
    }
}

std::uint32_t seldom(std::uint32_t man, float away) {
    if (ld16(man + 0x40) >= kFirstAttack) return 1;
    const float x = ldf(man), z = ldf(man + 8);
    for (std::uint32_t i = 0; i < g_players_there; ++i)
        if (std::hypot(x - g_players[i][0], z - g_players[i][1]) < kNearPlayer) return 1;
    away *= g_looks;
    if (const std::uint32_t kind = ld32(man + 0x19C); kind < kFirstWithoutName || (kind >= 0x200 && running() == Game::Empires)) away *= 0.5f;
    std::uint32_t frames = 1;
    for (int k = 0; k < 4; ++k)
        if (away > kFrom[g_detail - 1][k]) frames = kEvery[k];
    return frames;
}

// At every how many frames his pose is worked out
std::uint32_t frames_for(std::uint32_t record, std::uint32_t man) {
    float nearest = 1e9f, view = 0;
    for (std::uint32_t player = 0; player < 2; ++player) {
        const std::uint32_t place = ld32(record + player * 4);
        const int steps = place ? static_cast<std::int16_t>(ld16(place + 0x396)) : 0;
        if (steps <= 0) continue;
        const float away = static_cast<float>(steps) * 64.0f;
        if (away < nearest) nearest = away, view = ldf(here().view_far + player * kViewSize);
    }
    if (view <= 0) return 1;
    const float share = nearest / view;
    if (mode() == 3) return 1u << 30;
    if (g_detail == 4) return 1;
    const std::uint32_t set = g_detail ? seldom(man, nearest) : 1;
    if (settings().troops <= 192) return std::max(set, share < 2.0f ? 1u : 2u);  // these cost half a millisecond a frame, and fewer steps are seen on a large screen
    return std::max(set, share < 0.9f ? 1u : share < 1.6f ? 2u : share < 2.6f ? 3u : 4u);
}

}  // namespace

// ---------------------------------------------------------------- by the helping threads
namespace together {

constexpr std::uint32_t kStacks = 0x7FE0000, kStack = 0x4000;      // memory of ours: 16 KB for each worker
constexpr std::uint32_t kFewest = 24;                              // fewer people are not worth waking anybody
struct Program { std::uint32_t address; std::uint64_t key; };
constexpr Program kPrograms[] = {{0x50, 0x26DD2DFE787C76EAull}, {0x90, 0x9B4497F4AB7164B8ull}};  // joints; the length of an arm

SideCpu g_sides[crew::kMost];
std::uint32_t g_copied[crew::kMost];                               // the turn each of them was made ready for
std::uint16_t g_list[kMost];                                       // the records, those that hang together one after another and as the loop would take them
std::uint16_t g_first[kMost + 1];                                  // where the records of each job begin in it
std::int32_t g_cost[kMost];                                        // cycles; -1: not done here
std::uint32_t g_jobs = 0;

SideCpu &side(std::uint32_t worker) {
    SideCpu &s = g_sides[worker];
    if (g_copied[worker] != g_turn) {
        g_copied[worker] = g_turn;
        side_copy(s);
        s.cpu.r[29].d[0] = kStacks + (worker + 1) * kStack - 0x100;
    }
    return s;
}

void job(std::uint32_t n, std::uint32_t worker) {
    SideCpu &s = side(worker);
    for (std::uint32_t k = g_first[n]; k < g_first[n + 1]; ++k) {
        const std::uint32_t index = g_list[k];
        s.cpu.r[4].d[0] = index;
        g_cost[index] = static_cast<std::int32_t>(side_call(s, here().pose_routine, here().pose_back));
    }
}

// What does a pose write that is not his own? Everything else has to stay as it was, or the poses cannot be worked out side by side.
void check(std::uint32_t n) {
    static std::vector<std::uint8_t> before(kRamSize);
    std::memcpy(before.data(), g_ram, kRamSize);
    job(n, 0);
    const auto own = [](std::uint32_t record, std::uint32_t at) {
        const std::uint32_t man = character(ld32(record + 0x28)), bones = ld32(record + 0x10), number = ld16(record + 0x1E), moves = ld32(record + 0x30);
        std::uint32_t low = ~0u, high = 0;
        for (std::uint32_t i = 0; i < number; ++i)
            for (std::uint32_t k = 0; k < 2; ++k) low = std::min(low, ld32(bones + i * 0x90 + 0x80 + k * 4)), high = std::max(high, ld32(bones + i * 0x90 + 0x80 + k * 4) + 0x40);
        return (at >= (record & ~15u) && at < record + kDrawingSize) || (at >= (man & ~15u) && at < man + here().character_size) || (at >= (bones & ~15u) && at < bones + number * 0x90) ||
               (at >= low && at < high) || (moves && at + 16 > moves && at < moves + number * 0x30);  // the last: what his face or second movement is made from
    };
    for (std::uint32_t at = 0, told = 0; at < kRamSize && told < 6; at += 16) {
        if (!std::memcmp(&before[at], g_ram + at, 16) || (at >= kStacks && at < kStacks + kStack * crew::kMost)) continue;
        bool his = false;
        for (std::uint32_t k = g_first[n]; k < g_first[n + 1]; ++k) his = his || own(drawing_records() + g_list[k] * kDrawingSize, at);
        if (his) continue;
        const std::uint32_t record = drawing_records() + g_list[g_first[n]] * kDrawingSize;
        std::fprintf(stderr, "[crew] the pose of record %u (character %u, kind %u, bones at %X, %u together) writes %X\n", g_list[g_first[n]], ld32(record + 0x28), ld8(record + 0x2F),
                     ld32(record + 0x10), g_first[n + 1] - g_first[n], at), ++told;
    }
}

void begin() {
    for (std::int32_t &c : g_cost) c = -1;
    g_jobs = 0;
    if (settings().troops <= 48 || crew::size() < 2) return;  // the original number of people: exactly as the original does it
    for (const Program &p : kPrograms)
        if (!side_program(p.address, p.key)) return;
    const std::uint32_t last = here().pose_last + ld32(here().pose_more), records = drawing_records();
    if (last >= kMost) return;
    // Who has which record, and who sits on whom: a rider's bones hang on those of his horse, so the two are one job
    static std::array<std::uint16_t, kMost> record_of, rider_of;
    constexpr std::uint16_t kNone = 0xFFFF;
    record_of.fill(kNone), rider_of.fill(kNone);
    for (std::uint32_t i = 0; i <= last; ++i) {
        const std::uint32_t owner = ld32(records + i * kDrawingSize + 0x28);
        if (owner == kNobody || owner >= kMost) continue;
        record_of[owner] = static_cast<std::uint16_t>(i);
        if (const std::uint32_t horse = ld8_wide(character(owner) + 0x1AF); horse != kNobody && horse < kMost) rider_of[horse] = static_cast<std::uint16_t>(owner);
    }
    std::uint32_t people = 0;
    for (std::uint32_t i = last + 1; i-- > 0;) {
        const std::uint32_t owner = ld32(records + i * kDrawingSize + 0x28);
        if (owner == kNobody || owner < 2 || owner >= kMost) continue;
        const std::uint32_t man = character(owner);
        if (ld8_wide(man + 0x1AF) != kNobody) continue;  // he comes with his horse
        if (ld32(man + 0x108) != 0) continue;            // hangs on something else
        const std::uint32_t rider = rider_of[owner];
        if (rider != kNone && (rider < 2 || rider_of[rider] != kNone)) continue;
        g_first[g_jobs++] = static_cast<std::uint16_t>(people);
        const std::uint32_t other = rider != kNone ? record_of[rider] : kNone;
        if (other != kNone && other > i) g_list[people++] = static_cast<std::uint16_t>(other);  // the loop goes down
        g_list[people++] = static_cast<std::uint16_t>(i);
        if (other != kNone && other < i) g_list[people++] = static_cast<std::uint16_t>(other);
    }
    // the last job is left to the loop, so the registers end up as they always do
    if (people <= kFewest) {
        g_jobs = 0;
        return;
    }
    g_first[g_jobs--] = static_cast<std::uint16_t>(people);
    static const std::uint64_t checked = [] { const char *v = std::getenv("DW4_CREW_CHECK"); return v ? std::strtoull(v, nullptr, 10) : 0ull; }();
    if (checked && frame_count() == checked) {
        for (std::uint32_t n = 0; n < g_jobs; ++n) check(n);
        std::fprintf(stderr, "[crew] %u poses in %u jobs checked\n", g_first[g_jobs], g_jobs);
        return;
    }
    crew::run(g_jobs, job);
}

// The loop has come to one that is done
bool done(Cpu &c, std::uint32_t index) {
    if (&c != &g_cpu || !g_jobs || g_cost[index] < 0) return false;
    c.budget -= g_cost[index] - here().pose_skipped;
    return true;
}

}  // namespace together

// After a state was loaded: what is remembered here belongs to another moment
void forget() {
    for (Pose &p : g_poses) p.there = false;
    t_carried = ~0u;
}

// The poses of a frame begin
std::uint32_t new_turn(Cpu &) {
    ++g_turn;
    look_at_setting();
    hidden::look();
    far_models::every_frame();
    objects::every_frame();
    together::begin();
    return 0;
}

// In front of the work for one record that somebody has
std::uint32_t pose_wanted(Cpu &c) {
    t_carried = ~0u;
    if (const std::uint32_t i = (c.r[here().pose_record].w[0] - drawing_records()) / kDrawingSize; i < kMost && together::done(c, i)) return here().pose_done;
    const Settings &s = settings();
    if (!mode() || (s.troops <= 24 && s.troop_view <= 1)) return 0;
    const std::uint32_t record = c.r[here().pose_record].w[0], owner = c.r[here().pose_owner].w[0], index = (record - drawing_records()) / kDrawingSize;
    if (index >= kMost || ld8(record + 0x2F) != 0) return 0;
    const std::uint32_t man = ld32(here().characters) + owner * here().character_size, before = (ld32(kParity) ^ 1u) & 1u;
    Pose &p = g_poses[index];
    const bool unseen = hidden::from_everyone(record), back = p.hidden && !unseen;  // who comes into sight gets a fresh pose at once
    p.hidden = unseen;
    const std::uint32_t frames = mode() == 2 || unseen ? 4 : back ? 1 : frames_for(record, man);
    count(g_steps[std::min(frames, 4u)]);
    const bool rides = ld8_wide(man + 0x1AF) != kNobody;  // his bones hang on those of his horse
    if (owner < 2 || rides || frames < 2 || !p.there || p.owner != owner || !ld8(record + 0x2C + before) || (g_turn + index) % frames == 0) return 0;
    c.r[here().pose_man].sd[0] = static_cast<std::int32_t>(man);
    t_carried = record;
    return here().pose_half;  // his own place is worked out as always
}

// His own matrix is there and his bones are next
std::uint32_t pose_next(Cpu &c) {
    const std::uint32_t record = c.r[here().pose_record].w[0], man = c.r[here().pose_man].w[0], index = (record - drawing_records()) / kDrawingSize;
    if (index >= kMost) return 0;
    Pose &p = g_poses[index];
    const Matrix now = load(man + 0xC0);
    if (t_carried != record) {
        count(g_full);
        p.there = true;
        p.owner = c.r[here().pose_owner].w[0];
        std::memcpy(p.at, &now, sizeof p.at);
        return 0;
    }
    count(g_kept);
    t_carried = ~0u;
    // From where he stood at the last frame to where he stands now: back by the old matrix (turned over, as it only turns), forward by the new one
    float move[4][3];
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) move[i][k] = p.at[i] * now.m[0][k] + p.at[4 + i] * now.m[1][k] + p.at[8 + i] * now.m[2][k];
    for (int k = 0; k < 3; ++k) move[3][k] = now.m[3][k] - (p.at[12] * move[0][k] + p.at[13] * move[1][k] + p.at[14] * move[2][k]);
    const std::uint32_t parity = ld32(kParity) & 1u, bones = ld32(record + 0x10), number = ld16(record + 0x1E);
    for (std::uint32_t i = 0; i < number; ++i) {
        const std::uint32_t bone = bones + i * 0x90;
        const Matrix from = load(ld32(bone + 0x80 + (parity ^ 1u) * 4));
        Matrix to;
        for (int row = 0; row < 4; ++row) {
            const float *r = from.m[row];
            for (int k = 0; k < 3; ++k) to.m[row][k] = r[0] * move[0][k] + r[1] * move[1][k] + r[2] * move[2][k] + (row == 3 ? move[3][k] : 0.0f);
            to.m[row][3] = r[3];
        }
        store(ld32(bone + 0x80 + parity * 4), to);
    }
    std::memcpy(p.at, &now, sizeof p.at);
    // he himself counts as a bone (0x80 of his character): his world matrix is his own one, as nobody carries him
    store(ld32(man + 0x100 + parity * 4), now);
    st8(man + 0x10C, 1);
    st8(record + 0x2C + parity, 1);
    return here().pose_done;
}

void report() {
    std::fprintf(stderr, "[far] poses worked out %u, carried along %u; people at every frame %u, 2nd %u, 3rd %u, 4th or 6th %u\n", g_full.load(), g_kept.load(), g_steps[1].load(), g_steps[2].load(), g_steps[3].load(), g_steps[4].load());
    g_full = g_kept = 0;
    for (auto &n : g_steps) n = 0;
}

}  // namespace dw4ce::far_people
