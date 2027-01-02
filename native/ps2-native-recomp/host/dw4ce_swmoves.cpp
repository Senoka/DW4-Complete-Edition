// How the characters of Samurai Warriors move, where that game has rules Xtreme Legends does not know.
//
// The two games play a move with nearly the same routines (XL 0x1BFD90 what comes next, 0x1C0190 the next picture, 0x1C4F90 a move begins; Samurai Warriors 0x14D680, 0x14DFB0, 0x153870), so
// most of it is in the rows mods/build_sw1.py writes. What is left:
//
// The Musou. There it is a state (+0x260, bits 10 to 40; 0x27A450 begins it, 0x27B2A0 ends it). After the start and a stance he may do whatever he likes: his gauge loses 16 in every picture
// (0x14E3E0), his usual attacks are 1.2 times as fast (0x153B3C), and as long as the button is held come the slashes of the Musou, one cut off behind its blow for the next (0x152EF8). With the
// gauge empty the end comes by itself, in the middle of whatever he does (0x27B590). Until then no blow moves him (0x15BFA8), and none is his last.
//
// Running before a blow (Yukimura, Mitsuhide, Kunoichi; 0x14D850): the charge goes into a run forward, which lasts 30, 60 or 90 pictures by how often the button was pressed, or until he
// strikes; then comes the blow. Some of what follows carries them on as well, and Oichi skips forward.
//
// How it looks. A Musou begins with a light and, in the stance behind it, a sign painted with a brush (0x24A328, 0x24A520; dw4ce_swfx.cpp has that game's code for them). For the true one time
// stands still: 30 pictures after the start for 100 pictures, and in the last blow for 60 (0x27BDC0, 0x27B8A4). XL has the same for its own true Musou (0x12CD00).

#include "dw4ce_swmoves.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_guest_where.hpp"
#include "dw4ce_swfx.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dw4ce::swmoves {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u, kNone = ~0u;
// of somebody
constexpr std::uint32_t kMove = 0x40, kNext = 0x42, kPicture = 0x44, kLength = 0x48, kSpeed = 0x4C, kStands = 0x54, kMotion = 0x58, kRow = 0x5C, kAttack = 0x60, kAttacks = 0x68;
constexpr std::uint32_t kFalls = 0x74, kPushed = 0x6C, kPush = 0x70, kFaces = 0x84, kRuns = 0x1EC;  // pushed: whither and how far in this picture, half of it in the next (0x1D8AA0)
constexpr std::uint32_t kWho = 0x19C, kIndex = 0x1AE, kLife = 0x1DE, kMost = 0x1E2, kGauge = 0x1E4, kPressed = 0x220;
constexpr std::uint32_t kFirstAttack = 150, kPressedMusou = 4, kPressedAttack = 1, kHeld = 12;  // what is held stands 12 bits above what was pressed just now
// of a row of moves, of a row of attacks
constexpr std::uint32_t kFree = 4, kInTheAir = 0x20, kHovers = 0x200000, kSure = 0x40000, kRiding = 0x8000000, kHit = 0x180;
constexpr std::uint32_t kMusou = 4, kTrueMusou = 8, kAnyMusou = 0x40000C, kOfTwo = 0x400000, kAirCharge = 0x41, kSpecial = 0x40046C;  // the last: attacks that come in special cases only (Musou, in the air, on a horse, after running)
// what mods/build_sw1.py says of each of their rows
enum : std::uint8_t { runs = 1, begins_to_run = 2, goes_on = 4, while_held = 8, second = 0x10, third = 0x20, cut_off = 0x40, stance = 0x80 };
struct Step {
    std::uint8_t what, long_, follows, strikes, carries, keeps, ends, nothing;
};
constexpr std::uint32_t kStart = 169, kTrueStart = 173, kRidingStart = 204, kEnd = 172, kTrueEnd = 176, kRidingEnd = 207, kTrueLast = 181, kTogetherLast = 189;

// For each of the two players, in the game's memory, so that a saved state has it; in Empires also for each of the 19 whom the computer plays, in XL for those who lead a squad with a weapon of theirs (dw5::slot_of)
constexpr std::uint32_t kPlace = own::kGuests.at + 0x340, kPlaceSize = 0x20, kLevel = 0, kRun = 4, kCarried = 8, kSince = 12, kStill = 16, kStillFor = 20;
constexpr std::uint32_t kView = kPlace + 2 * kPlaceSize;  // the camera as it was before the first cut, 0x58 bytes; then: which cut it is in (+1), for how many pictures
constexpr std::uint32_t kCut = kView + 0x58, kCutFor = kView + 0x5C;
constexpr std::uint32_t kPlacesHere = dw5::kOfEmpires + 0x1C00;
static_assert(kPlacesHere + (dw5::kSlots - 2) * kPlaceSize <= dw5::kOfEmpires + 0x2000);
constexpr std::uint32_t place(std::uint32_t p) { return p < 2 ? kPlace + p * kPlaceSize : kPlacesHere + (p - 2) * kPlaceSize; }
// XL's: what the coming step of the game shall do, how long time has stood still, the count with which that is over
constexpr std::uint32_t kTimeStands = 0x10000;
std::uint32_t step_now() { return here().flags; }  // what the game does in this step; 4 behind it what it shall do in the next
// of a view
constexpr std::uint32_t kEye = 0x30, kLooksAt = 0x40, kTilt = 0x28, kAngle = 0x98, kAngleMore = 0x9C, kViewNumber = 0xCC;
constexpr std::uint32_t kPicturesStart = 102, kPicturesEnd = 61;

float real(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void put(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }
unsigned long long now() { return static_cast<unsigned long long>(frame_count()); }

bool logs() {
    static const bool on = std::getenv("DW4_DW5_LOG") != nullptr;
    return on;
}

// Whose rules are his: which player he is, when he plays one of them; from 2 on those of one the computer plays
std::uint32_t player(std::uint32_t man) {
    const std::uint32_t p = dw5::slot_of(man);
    return p < dw5::kSlots && dw5::steps_of(p) ? p : kNone;
}
const Step &step(std::uint32_t p, std::uint32_t row) { return reinterpret_cast<const Step *>(dw5::steps_of(p))[row & 0xFF]; }
std::uint32_t attack(std::uint32_t man, std::uint32_t row) { return ld32(man + kAttacks) + (row - kFirstAttack) * 0x20; }
bool starts(std::uint32_t move) { return move == kStart || move == kTrueStart || move == kRidingStart; }

// Only for one player, and in no duel
bool scene(std::uint32_t p = 0) { return p < 2 && !two_players() && !(ld32(step_now()) & guests::at().duel); }

void time_stands(std::uint32_t p, std::uint32_t pictures) {
    const std::uint32_t at = place(p);
    st32(at + kStill, 0), st32(at + kStillFor, pictures), st32(step_now() + 4, ld32(step_now() + 4) | kTimeStands << p);
    if (logs()) std::fprintf(stderr, "[swmoves] %llu: time stands still for %u pictures\n", now(), pictures);
}

// The view as its numbers say; turned: to what it looks at
void look(Cpu &c, std::uint32_t view, bool turned) {
    Guest g(c);
    if (turned) g.arg(0, view), g.call(guests::at().view_looks);
    g.arg(0, view), g.call(here().view_turned);
    g.arg(0, guests::at().side_matrices[0] + ld32(view + kViewNumber) * 0x40), g.arg(1, view + kEye), g.arg(2, view + 0x10), g.arg(3, view), g.call(guests::at().matrix_looks);
}

// Somebody between the camera and him, or right before it
bool in_the_way(std::uint32_t man, std::uint32_t view) {
    const float x = real(view + kEye), z = real(view + kEye + 8), dx = real(man) - x, dz = real(man + 8) - z, far = dx * dx + dz * dz;
    for (std::uint32_t i = 0; i < people(); ++i) {
        const std::uint32_t other = character(i);
        if (other == man || ld8(other + 0x193) == 0) continue;  // (nobody who is not drawn)
        const float ox = real(other) - x, oz = real(other + 8) - z, along = std::clamp((ox * dx + oz * dz) / std::max(far, 1.0f), 0.0f, 1.0f), ax = ox - along * dx, az = oz - along * dz;
        if (ax * ax + az * az < 70.0f * 70.0f) return true;
    }
    return false;
}

// Where the camera is meanwhile, for each of the four cuts one of three places, which everybody has of his own (0x163C00, 0x1632C0, 0x51BE80): with the 16th picture of the start, with the
// 50th and the 65th of the standstill, where it goes back with the 85th, and with the 20th of the last blow, until the 45th. Eight numbers: beside him, up (negative) and before him the eye,
// the same of what it looks at, how it is tilted, how wide it sees
void cut(Cpu &c, std::uint32_t p, std::uint32_t man, std::uint32_t which) {
    const std::uint32_t view = here().views;
    const float *const shots = dw5::shots_of(p);
    if (!shots) return;
    if (!ld32(kCut)) {
        for (std::uint32_t i = 0; i < 0x50; i += 4) st32(kView + i, ld32(view + i));
        st32(kView + 0x50, ld32(view + kAngle)), st32(kView + 0x54, ld32(view + kAngleMore));
    }
    const float sine = std::sin(real(man + kFaces)), cosine = std::cos(real(man + kFaces)), x = real(man), y = real(man + 0x94), z = real(man + 8);
    const auto place = [&](std::uint32_t at, const float *is) { put(at, x + is[0] * cosine + is[2] * sine), put(at + 4, y + is[1]), put(at + 8, z + is[2] * cosine - is[0] * sine); };
    static const char *const wanted = std::getenv("DW4_SWSHOT");  // for tests: always this one of the three
    const std::uint32_t first = wanted ? static_cast<std::uint32_t>(std::atoi(wanted)) : static_cast<std::uint32_t>(frame_count() / 8), who = dw5::samurai_of(p);
    for (std::uint32_t i = 0; i < 6; ++i) {  // one that no wall stands before, and nobody; the last three times only no wall
        const float *is = shots + 8 * (3 * which + (first + i) % 3);
        place(view + kEye, is), place(view + kLooksAt, is + 3);
        put(view + kTilt, is[6]), put(view + kAngle, 2 * 57.29578f * std::atan(std::tan(is[7] * (who < 15 || who > 18 ? 0.7f : 0.5f)) / 0.75f)), put(view + kAngleMore, 0);  // (1.4 times as wide, but for the last four, 0x1641AC; theirs is from top to bottom, XL's from side to side)
        if (wanted || (!wall_between(c, x, z, real(view + kEye), real(view + kEye + 8)) && (i > 2 || !in_the_way(man, view)))) break;
    }
    st32(kCut, which + 1), st32(kCutFor, 0);
    if (static const bool joints = std::getenv("DW4_SWJOINTS") != nullptr; joints) {  // where they are, as zuoci/sw1/joints.py tells it of the original
        const std::uint32_t his = drawing_records() + ld8(man + 0x196) * 0x40u, all = ld32(his + 0x10);
        for (std::uint32_t k = 0; k < 64; ++k)
            if (const std::uint32_t at = ld32(all + k * 0x90 + 0x80); at > 0x10000 && at < 0x10000000) {
                const float dx = real(at + 0x30) - x, dy = real(at + 0x34) - real(man + 4), dz = real(at + 0x38) - z;
                std::fprintf(stderr, "[joint] %u: beside %.0f up %.0f before %.0f\n", k, dx * cosine - dz * sine, -dy, dx * sine + dz * cosine);
            }
    }
    if (logs()) std::fprintf(stderr, "[swmoves] %llu: cut %u, the camera at %.0f %.0f %.0f, he at %.0f %.0f %.0f\n", now(), which, real(view + kEye), real(view + kEye + 4), real(view + kEye + 8), x, y, z);
}
void cut_ends(Cpu &c) {
    const std::uint32_t view = here().views;
    if (!ld32(kCut)) return;
    st32(kCut, 0);
    for (std::uint32_t i = 0; i < 0x50; i += 4) st32(view + i, ld32(kView + i));
    st32(view + kAngle, ld32(kView + 0x50)), st32(view + kAngleMore, ld32(kView + 0x54));
    look(c, view, false);
    if (logs()) std::fprintf(stderr, "[swmoves] %llu: the camera goes back\n", now());
}
// In every picture of a cut: it shakes, by 5 (the last by 10) and then four fifths of that in every picture (0x1681D0)
void cut_goes_on(Cpu &c) {
    const std::uint32_t view = here().views, n = ld32(kCutFor);
    const float by = (ld32(kCut) == 4 ? 10.0f : 5.0f) * std::pow(0.8f, static_cast<float>(n)), way = static_cast<float>(now() * 137 % 360) * 0.0174533f, across = real(view + 0x24) - 1.5707963f;
    const float where[3] = {real(view + kLooksAt), real(view + kLooksAt + 4), real(view + kLooksAt + 8)};
    put(view + kLooksAt, where[0] + std::cos(way) * by * std::sin(across)), put(view + kLooksAt + 4, where[1] + std::sin(way) * by), put(view + kLooksAt + 8, where[2] + std::cos(way) * by * std::cos(across));
    look(c, view, true);
    for (std::uint32_t i = 0; i < 3; ++i) put(view + kLooksAt + 4 * i, where[i]);
    st32(kCutFor, n + 1);
}

// This move comes next, as soon as the one of now has got to the picture `from`
void then(std::uint32_t man, std::uint32_t row, float from) {
    st16(man + kNext, static_cast<std::uint16_t>(row));
    put(man + kLength, std::min(from, static_cast<float>(ld32(ld32(man + kMotion) + 4))));
}

}  // namespace

void forget() {
    for (std::uint32_t i = 0; i < 2 * kPlaceSize + 0x60; i += 4) st32(kPlace + i, 0);
    for (std::uint32_t p = 2; p < dw5::kSlots; ++p)
        for (std::uint32_t i = 0; i < kPlaceSize; i += 4) st32(place(p) + i, 0);
}

bool lasts(std::uint32_t p) { return ld32(place(p) + kLevel) != 0; }
bool anybody() {
    for (std::uint32_t p = 0; p < dw5::slots(); ++p)
        if (lasts(p)) return true;
    return false;
}
bool close_up() { return ld32(kCut) != 0; }

bool begins_now() {
    for (std::uint32_t i = 0; i < people(); ++i)
        if (const std::uint32_t man = character(i); player(man) != kNone && (starts(ld16(man + kMove)) || starts(ld16(man + kNext)))) return true;
    return false;
}

// 0x1C44A0: which attack the buttons ask for (a0 who); v0 1: it is noted what comes next and when
std::uint32_t buttons(Cpu &c) {
    const std::uint32_t man = c.r[4].w[0], p = player(man);
    if (p == kNone) return 0;
    const std::uint32_t at = place(p), move = ld16(man + kMove), flags = ld32(ld32(man + kRow)), pressed = ld32(man + kPressed), level = ld32(at + kLevel);
    const bool attacks = move >= kFirstAttack;
    const Step &is = step(p, attacks ? move : 0);
    const auto done = [&] { return c.r[2].sd[0] = 1, c.r[31].w[0] | kReturn; };
    if (is.what & runs && (!ld32(at + kRun) || pressed & kPressedAttack)) {
        Guest g(c);
        g.argf(0, 0), g.arg(0, is.strikes), g.arg(1, ld8_wide(man + kIndex)), g.call(here().motion_begins);
        st32(at + kRun, 0);
        if (logs()) std::fprintf(stderr, "[swmoves] %llu: he has run far enough, now %u\n", now(), is.strikes);
        return done();
    }
    if (!attacks && !(flags & kFree)) return 0;
    const float picture = real(man + kPicture), chain = attacks ? static_cast<float>(ld8(ld32(man + kAttack) + 9)) : picture + real(man + kSpeed);
    if (picture >= chain) return 0;
    const bool open = is.what & goes_on || (!attacks && !(flags & (kInTheAir | kRiding)));
    // the slashes of the Musou
    if (level && level < 3 && static_cast<std::int16_t>(ld16(man + kGauge)) >> 4 > 0 && pressed >> kHeld & kPressedMusou)
        for (std::uint32_t row = 255; row >= kFirstAttack; --row)
            if (const Step &s = step(p, row); s.what & while_held && ld32(attack(man, row) + 4) & (level == 1 ? kMusou : kTrueMusou) && (s.follows == move || (!s.follows && open))) return then(man, row, chain), done();
    // and from the stance behind the start he goes into any attack
    if (is.what & goes_on)
        for (std::uint32_t row = 246; row >= kFirstAttack; --row) {
            const std::uint32_t a = attack(man, row), code = ld32(a);
            if (code && code < 0x80000000 && (code & pressed) == code && !ld8(a + 8) && !(ld32(a + 4) & kSpecial)) return then(man, row, chain), done();
        }
    return 0;
}

// 0x1A4120: the light in which a Musou begins (a0 who). Theirs is another
std::uint32_t flash(Cpu &c) {
    const std::uint32_t man = c.r[4].w[0], p = player(man);
    return p != kNone && swfx::musou(c, p, 0, ld16(man + kMove) == kTrueStart ? 2 : 1) ? c.r[31].w[0] | kReturn : 0;
}

// 0x1EE110: once in every picture while time stands still for a true Musou, the camera (a1 who)
std::uint32_t still(Cpu &c) {
    const std::uint32_t man = c.r[5].w[0], p = player(man);
    if (p == kNone) return 0;
    const std::uint32_t at = place(p), pictures = ld32(at + kStillFor), n = ld32(at + kStill) + 1;
    if (!pictures) return 0;
    st32(at + kStill, n);
    swfx::stands(c);
    if (pictures == kPicturesStart && (n == 51 || n == 66)) cut(c, p, man, n == 51 ? 1 : 2);
    if (pictures == kPicturesStart && n == 86) cut_ends(c);  // (that game counts from 0)
    if (ld32(kCut)) cut_goes_on(c);
    if (n >= pictures) st32(guests::at().counter, guests::at().enough), st32(at + kStillFor, 0);
    return c.r[31].w[0] | kReturn;
}

// 0x1E1810: the camera follows a player (a0: whose), once in every picture
std::uint32_t follows(Cpu &c) {
    if (!ld32(kCut) || ld8(c.r[4].w[0] + 13) != 0) return 0;
    if (!scene()) return cut_ends(c), 0;
    return cut_goes_on(c), c.r[31].w[0] | kReturn;
}

// 0x1C1A70: what the stick does to him (a0). While an attack carries him he only turns with it (the end of 0x1BFD90); XL would end it like a walk
std::uint32_t stick(Cpu &c) {
    const std::uint32_t man = c.r[4].w[0], move = ld16(man + kMove), p = move >= kFirstAttack ? player(man) : kNone;
    return p != kNone && (step(p, move).what & runs || step(p, move).carries) ? c.r[31].w[0] | kReturn : 0;
}

// 0x1BC990: what a blow does to him (a2 who; t2, t3: one of the special cases); v0 the move, -1 none
std::uint32_t struck(Cpu &c) {
    const std::uint32_t man = c.r[6].w[0], p = player(man);
    if (p == kNone || !lasts(p) || c.r[10].w[0] || c.r[11].w[0]) return 0;
    st32(man + kPush, 0), st32(man + kFalls, 0);
    c.r[2].sd[0] = -1;
    return c.r[31].w[0] | kReturn;
}
// 0x1C6790: his life becomes less (a0 his number, a2 whether that may be his end)
std::uint32_t hurt(Cpu &c) {
    if (const std::uint32_t p = player(character(c.r[4].w[0] & 0xFFFF)); p != kNone && lasts(p)) c.r[6].sd[0] = 0;
    return 0;
}

// 0x1C66A0: his gauge becomes more or less (a0 his number, a1 by how much). Blows he deals and takes add nothing now (0x15C9D0, 0x15CA20); what fills it at once does
std::uint32_t gains(Cpu &c) {
    const std::int32_t by = static_cast<std::int16_t>(c.r[5].w[0]);
    if (by <= 0 || by >= 0x1900) return 0;
    if (const std::uint32_t p = player(character(c.r[4].w[0] & 0xFF)); p != kNone && lasts(p)) c.r[5].sd[0] = 0;
    return 0;
}

// 0x1C0EF0: the way of the move that ends is added to where he is (a0 his number). Not when the next one begins from there (0x14FFB0)
std::uint32_t way(Cpu &c) {
    const std::uint32_t man = character(c.r[4].w[0]), p = player(man), move = ld16(man + kMove);
    return p != kNone && move >= kFirstAttack && step(p, move).keeps && ld16(man + kNext) == ld8(ld32(man + kRow) + 8) ? c.r[31].w[0] | kReturn : 0;
}

// How long his weapon is for the one who strikes (`man`; f20 the factor the game has just chosen, its own 2 for some attacks and 1.5 with an item): while a Musou lasts twice as long, for every
// attack (0x159D68 for people, 0x159848 for things, 0x219D20 for the ribbon behind it). The state ends with the last move (flag 20000 of its row), which is not long any more; the blows right before
// that in the true one, and the Musou two do together, are, though kLevel has gone back by then.
std::uint32_t reach(Cpu &c, std::uint32_t man) {
    const std::uint32_t move = ld16(man + kMove), p = move >= kFirstAttack ? player(man) : kNone;
    if (p == kNone || move == kEnd || move == kTrueLast || move == kTogetherLast || move == kRidingEnd || move == kRidingEnd + 1) return 0;
    if (lasts(p) || ld32(ld32(man + kAttack) + 4) & kAnyMusou) c.f[20] = std::bit_cast<std::uint32_t>(2.0f);
    return 0;
}

// 0x1C0930: once in every picture for everybody (a0), when his move has gone on: his gauge
std::uint32_t each_frame(Cpu &c) {
    const std::uint32_t man = character(c.r[4].w[0]), p = player(man);
    if (p == kNone) return 0;
    const std::uint32_t at = place(p), move = ld16(man + kMove), flags = ld32(ld32(man + kRow));
    const bool attacks = move >= kFirstAttack;
    const Step &is = step(p, attacks ? move : 0);
    const float chain = attacks ? static_cast<float>(ld8(ld32(man + kAttack) + 9)) : 0;
    if (is.what & begins_to_run) st32(at + kRun, is.long_);
    else if (const std::uint32_t left = ld32(at + kRun)) st32(at + kRun, is.what & runs ? left - 1 : 0);
    // some attacks carry him forward by themselves (0x1EDC08), what XL has for walking only: as a push, so that walls hold him
    if (is.carries) {
        const float own = real(man + kRuns);
        put(man + kPush, is.carries == 1 ? own : is.carries == 2 ? 20.0f : std::min(own + 3, 20.0f)), st32(man + kPushed, ld32(man + kFaces));
    } else if (ld32(at + kCarried)) {
        st32(man + kPush, 0);
    }
    st32(at + kCarried, is.carries);
    if (attacks && flags & kInTheAir && (flags & kHovers || (ld32(ld32(man + kAttack) + 4) & kAirCharge) == kAirCharge)) st32(man + kFalls, 0);  // he stays up for as long as that lasts (0x1EBE70, 0x1EBEF8)
    const float here_now = std::floor(real(man + kPicture)), before = std::floor(real(man + kPicture) - real(man + kSpeed));
    if (is.what & stance && here_now >= 12 && before < 12) swfx::musou(c, p, 1, ld32(at + kLevel) == 2 ? 2 : 1);
    if (is.what & cut_off) put(man + kLength, std::min(real(man + kLength), chain));

    std::uint32_t level = ld32(at + kLevel);
    if (!level && starts(move) && real(man + kPicture) <= 1) {
        level = move == kStart ? 1 : move == kTrueStart ? 2 : 3;
        st32(at + kSince, 0), st32(at + kLevel, level), st16(man + kGauge, static_cast<std::uint16_t>(ld16(man + kMost) << 4));
        if (logs()) std::fprintf(stderr, "[swmoves] %llu: his Musou begins, %u\n", now(), level);
    }
    const auto reaches = [&](float k) { return here_now >= k && before < k; };
    if (ld32(kCut) && p < 2 && !(move == kTrueStart || is.what & stance || move == kTrueLast)) cut_ends(c);
    if (move == kTrueStart && reaches(16) && scene(p)) cut(c, p, man, 0);
    if (level == 2) {
        st32(at + kSince, ld32(at + kSince) + 1);
        if (ld32(at + kSince) == 32 && scene(p)) time_stands(p, kPicturesStart);  // (two more: it is counted from the picture before his first)
    } else if (move == kTrueLast) {
        if (reaches(20) && scene(p)) cut(c, p, man, 3);
        if (reaches(30)) {
            swfx::musou(c, p, 2, 2);
            if (scene(p)) time_stands(p, kPicturesEnd);
        }
        if (reaches(45) && p < 2) cut_ends(c);
    }
    const std::uint32_t end = level == 1 ? kEnd : level == 2 ? kTrueEnd : kRidingEnd;
    const bool of_two = attacks && ld32(ld32(man + kAttack) + 4) & kOfTwo;  // the one two players do together is XL's, with an end of its own
    if (level && (move == end || of_two || static_cast<std::int16_t>(ld16(man + kLife)) <= 0)) {
        st32(at + kLevel, 0), level = 0;
        if (logs()) std::fprintf(stderr, "[swmoves] %llu: his Musou ends\n", now());
    }
    if (!level) return 0;
    st32(man + kStands, 0);
    float picture = real(man + kPicture);
    std::int32_t gauge = static_cast<std::int16_t>(ld16(man + kGauge));
    if (!attacks || !(ld32(ld32(man + kAttack) + 4) & kAnyMusou)) {  // in those the game takes as much by itself
        gauge = std::max(gauge - 16, 0);
        st16(man + kGauge, static_cast<std::uint16_t>(gauge));
        if (attacks) {  // faster, but no picture may be left out at which something happens: the sound, the cry, the first and the last of the blow, where the next begins
            const std::uint32_t row = ld32(man + kRow), a = ld32(man + kAttack);
            if (const float whole = std::round(picture); picture < whole && whole - picture < 0.01f) put(man + kPicture, picture = whole);  // ten times 1.2 is a little less than 12
            float to = picture + 1.2f;
            for (const std::uint32_t k : {std::uint32_t{ld16(row + 12)}, std::uint32_t{ld8(a + 9)}, std::uint32_t{ld8(a + 0xC)}, std::uint32_t{ld8(a + 0xD)}, std::uint32_t{ld8(a + 0x17)}})
                if (const float it = static_cast<float>(k); k != 0xFF && std::floor(picture) < it && std::floor(to) > it) to = it;
            put(man + kSpeed, to - picture);
        }
    }
    if (gauge >> 4 > 0 || ld16(man + kNext) == end) return 0;
    if (is.what & (second | third)) {  // he finishes what he has begun: the second slash, the third, and then the end
        if (picture >= chain) return 0;
        then(man, is.what & second && is.ends ? is.ends : end, chain);
    } else if (!(flags & (kSure | kInTheAir)) || flags & (kRiding | kHit)) {
        then(man, end, picture);
    }
    return 0;
}

}  // namespace dw4ce::swmoves
