// Dynasty Warriors 4 Complete Edition: people close to the camera are cut away where the original does (see dw4ce.cpp for how hooks work).
//
// The vector program that draws people leaves out every triangle that is too close to the camera. It does not compare distances: it compares the
// depth before the division, A - B * distance, with one of three numbers built into it (word 3 of quadword 0 of its memory, put there when it is
// started at 0x60, 0x70 or 0x80). A and B depend on how far one sees. With three times the view the last of the numbers, meant for 115 units,
// stands for 205, with five times for 296: whole soldiers beside the player lost their bodies and only a face was left.
//
// So behind the start of the program its number is replaced by the one that means the original distance. With the original view nothing is added.
// And while the camera is close to a character of Samurai Warriors (dw4ce_swmoves.cpp) everybody is drawn from where depth begins.
//
// Tests: DW4_NEAR=0 leaves the program's own numbers.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_swmoves.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"

#include <bit>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace dw4ce::near_people {

using namespace ps2;

namespace {

constexpr std::uint32_t kViewSize = 36;
constexpr double kNearest = 64.0, kBeyond = 1000.0;  // where depth begins, and how far behind the fog it ends

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }
bool on() {
    static const bool v = [] { const char *e = std::getenv("DW4_NEAR"); return !e || std::atoi(e) != 0; }();
    return v;
}

// The number that means, in the view being drawn, the distance `number` means with the original one; 0: it cannot be told
float number_for(double number, std::uint32_t view, int times) {
    float m[4][4];
    for (std::uint32_t i = 0; i < 16; ++i) m[i / 4][i % 4] = ldf(here().view_matrix + view * 0x40 + i * 4);
    int row = 0;
    for (int i = 1; i < 3; ++i)
        if (std::fabs(m[i][3]) > std::fabs(m[row][3])) row = i;
    if (!(std::fabs(m[row][3]) > 0.1f)) return 0;
    const double slope = double(m[row][2]) / m[row][3], shift = m[3][2] - slope * m[3][3];  // depth = shift + slope * distance
    const double before = double(ldf(here().view_far + view * kViewSize)) + kBeyond, now = (before - kBeyond) * times + kBeyond;
    if (!(before > 2000.0) || !std::isfinite(slope + shift) || !(slope < 0) || std::fabs(shift / -slope / now - 1.0) > 0.02) return 0;  // not a view made with these distances
    // depth is made in two steps, (distance * (far + near) - 2 * far * near) / (far - near) and then a * that + b * distance
    const double a = shift * (now - kNearest) / (-2.0 * now * kNearest), b = slope - a * (now + kNearest) / (now - kNearest);
    const double slope0 = a * (before + kNearest) / (before - kNearest) + b, shift0 = a * -2.0 * before * kNearest / (before - kNearest);
    if (!(slope0 < 0)) return 0;
    const double distance = (number - shift0) / slope0;
    return distance > 0 && distance < 1000.0 ? static_cast<float>(shift + slope * distance) : 0;
}

}  // namespace

// The program has been put into the drawing list (s1) for the view s2: its start and two more words, and the list is about to be filled up
std::uint32_t program_started(Cpu &c) {
    const int times = settings().level_view;
    const bool close = running() == Game::Xl && swmoves::close_up();
    if ((times <= 1 && !close) || !on()) return 0;
    const std::uint32_t list = c.r[17].w[0], view = c.r[18].w[0], at = ld32(list);
    if (view > 2 || (at & 3)) return 0;
    double number = 0;
    switch (ld32(at - 12)) {
    case 0x1500000Cu: number = 4194304.0; break;
    case 0x1500000Eu: number = 4192000.0; break;
    case 0x15000010u: number = 4166400.0; break;
    default: return 0;
    }
    if (close) number = 4194304.0;
    const float mine = number_for(number, view, times);
    if (!(mine > 0)) return 0;
    const std::uint32_t words[] = {0x10000000u,               // wait until the program has put its own number there
                                   0x20000000u, 0x3F3F3F3Fu,  // of what follows only the last word is written
                                   0x7C010000u, 0, 0, 0, std::bit_cast<std::uint32_t>(mine),  // one quadword to the beginning of its memory
                                   0x20000000u, 0};
    for (std::uint32_t i = 0; i < std::size(words); ++i) st32(at + i * 4, words[i]);
    st32(list, at + static_cast<std::uint32_t>(sizeof words));
    return 0;
}

}  // namespace dw4ce::near_people
