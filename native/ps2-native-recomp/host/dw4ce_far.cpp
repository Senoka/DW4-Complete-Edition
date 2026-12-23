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
// Tests: DW4_FAR=0 switches it off, DW4_FAR=all does it for everybody but the players; DW4_COUNT prints how many there are.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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
std::uint32_t g_carried = ~0u;  // the record whose bones only move along this time
std::uint32_t g_full = 0, g_kept = 0;
std::array<std::uint32_t, 5> g_steps{};

int mode() {
    static const int m = [] { const char *v = std::getenv("DW4_FAR"); return !v ? 1 : *v == 'a' ? 2 : std::atoi(v) != 0 ? 1 : 0; }();
    return m;
}

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }

struct Matrix { float m[4][4]; };
Matrix load(std::uint32_t at) { Matrix x; std::memcpy(&x, g_ram + at, sizeof x); return x; }
void store(std::uint32_t at, const Matrix &x) { std::memcpy(g_ram + at, &x, sizeof x); }

// At every how many frames his pose is worked out
std::uint32_t frames_for(std::uint32_t record) {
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
    if (settings().troops <= 192) return share < 2.0f ? 1 : 2;  // these cost half a millisecond a frame, and fewer steps are seen on a large screen
    return share < 0.9f ? 1 : share < 1.6f ? 2 : share < 2.6f ? 3 : 4;
}

}  // namespace

// After a state was loaded: what is remembered here belongs to another moment
void forget() {
    for (Pose &p : g_poses) p.there = false;
    g_carried = ~0u;
}

// The poses of a frame begin
std::uint32_t new_turn(Cpu &) {
    ++g_turn;
    hidden::look();
    far_models::every_frame();
    return 0;
}

// In front of the work for one record that somebody has
std::uint32_t pose_wanted(Cpu &c) {
    g_carried = ~0u;
    const Settings &s = settings();
    if (!mode() || (s.troops <= 24 && s.troop_view <= 1)) return 0;
    const std::uint32_t record = c.r[here().pose_record].w[0], owner = c.r[here().pose_owner].w[0], index = (record - drawing_records()) / kDrawingSize;
    if (index >= kMost || ld8(record + 0x2F) != 0) return 0;
    const std::uint32_t man = ld32(here().characters) + owner * here().character_size, before = (ld32(kParity) ^ 1u) & 1u;
    Pose &p = g_poses[index];
    const bool unseen = hidden::from_everyone(record), back = p.hidden && !unseen;  // who comes into sight gets a fresh pose at once
    p.hidden = unseen;
    const std::uint32_t frames = mode() == 2 || unseen ? 4 : back ? 1 : frames_for(record);
    ++g_steps[frames];
    const bool rides = ld8_wide(man + 0x1AF) != kNobody;  // his bones hang on those of his horse
    if (owner < 2 || rides || frames < 2 || !p.there || p.owner != owner || !ld8(record + 0x2C + before) || (g_turn + index) % frames == 0) return 0;
    c.r[here().pose_man].sd[0] = static_cast<std::int32_t>(man);
    g_carried = record;
    return here().pose_half;  // his own place is worked out as always
}

// His own matrix is there and his bones are next
std::uint32_t pose_next(Cpu &c) {
    const std::uint32_t record = c.r[here().pose_record].w[0], man = c.r[here().pose_man].w[0], index = (record - drawing_records()) / kDrawingSize;
    if (index >= kMost) return 0;
    Pose &p = g_poses[index];
    const Matrix now = load(man + 0xC0);
    if (g_carried != record) {
        ++g_full;
        p.there = true;
        p.owner = c.r[here().pose_owner].w[0];
        std::memcpy(p.at, &now, sizeof p.at);
        return 0;
    }
    ++g_kept;
    g_carried = ~0u;
    // From where he stood at the last frame to where he stands now: back by the old matrix (turned over, as it only turns), forward by the new one
    float move[4][3];
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) move[i][k] = p.at[i] * now.m[0][k] + p.at[4 + i] * now.m[1][k] + p.at[8 + i] * now.m[2][k];
    for (int k = 0; k < 3; ++k) move[3][k] = now.m[3][k] - (p.at[12] * move[0][k] + p.at[13] * move[1][k] + p.at[14] * move[2][k]);
    const std::uint32_t parity = ld32(kParity) & 1u, bones = ld32(record + 0x10), count = ld16(record + 0x1E);
    for (std::uint32_t i = 0; i < count; ++i) {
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
    std::fprintf(stderr, "[far] poses worked out %u, carried along %u; people at every frame %u, 2nd %u, 3rd %u, 4th %u\n", g_full, g_kept, g_steps[1], g_steps[2], g_steps[3], g_steps[4]);
    g_full = g_kept = 0;
    g_steps.fill(0);
}

}  // namespace dw4ce::far_people
