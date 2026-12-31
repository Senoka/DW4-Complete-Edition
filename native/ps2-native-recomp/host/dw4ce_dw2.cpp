// DW2 Mode: the stages of Dynasty Warriors 2 in Xtreme Legends (docs/06_DW2_MODE.md). mods/build_dw2.py makes dw2.bin out of the player's two discs, when he
// has both: for each stage the files the game reads for one of its own. While such a stage is played, the game gets those instead. Without dw2.bin there is
// nothing of this anywhere.

#include "dw4ce_dw2.hpp"

#include "dw4ce.hpp"

#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"
#include "ps2/disc.hpp"
#include "ps2/os.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace dw4ce::dw2 {

using namespace ps2;

namespace {

constexpr std::uint32_t kMark = 0x4D325744, kVersion = 1, kSectors = 0xD00000;  // "DW2M"; where our files are on the disc
constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kGameTable = 0x453320, kTable = own::kDw2.at;           // sector and size of each file: the game's, ours

// Who asks for which file of a stage: where the question comes back to (in the order of dw2.bin)
constexpr std::uint32_t kAsked[] = {0x1897D8, 0x1899E8, 0x165020, 0x165004, 0x15D160, 0x17E2A0, 0x195128};
constexpr std::uint32_t kPage = std::size(kAsked) + 3, kBrief = kPage + 1, kFiles = kBrief + 1;      // behind them ways, corner map and battle for who fights on the other side; the page's pictures; the small map of the briefing

constexpr std::uint32_t kEight = 8;
constexpr std::uint32_t kRoads = 3, kStates = 0x3048B0, kStageByte = 0x46ECF5;
// The game asks tables for some things of a stage, by the number of the one it believes to be in. While ours is played its row there is ours
constexpr std::uint32_t kBattle = 5, kSky = 6, kCornerMap = 0x357BA0, kHeaven = 0x31BC40;  // the corner map's place (blocks of 5,000) and size (dots of 500); what is in the sky
struct Lent {
    std::uint32_t at;
    std::uint8_t was;
};
std::vector<Lent> g_lent;
void lend(std::uint32_t at, std::uint8_t value) { g_lent.push_back({at, ld8(at)}), st8(at, value); }
void give_back() {
    while (!g_lent.empty()) st8(g_lent.back().at, g_lent.back().was), g_lent.pop_back();
}

struct Stages {
    std::uint32_t count = 0;
    std::vector<std::uint32_t> places;  // for each file of each stage sector and size
};
const Stages &stages() {
    static const Stages stages = [] {
        Stages s;
        std::vector<std::uint8_t> file;
        if (std::FILE *in = os::open(g_options.game_dir + "/dw2.bin", "rb")) {
            std::fseek(in, 0, SEEK_END);
            file.resize(static_cast<std::size_t>(std::ftell(in)));
            std::fseek(in, 0, SEEK_SET);
            if (std::fread(file.data(), 1, file.size(), in) != file.size()) file.clear();
            std::fclose(in);
        }
        std::uint32_t head[4]{};
        if (file.size() > 2048) std::memcpy(head, file.data(), sizeof head);
        if (head[0] != kMark || head[1] != kVersion || head[2] > 8 || head[3] != kFiles) return s;
        s.count = head[2];
        s.places.resize(s.count * kFiles * 2);
        std::memcpy(s.places.data(), file.data() + sizeof head, s.places.size() * 4);
        std::fprintf(stderr, "[dw2] %u stages of Dynasty Warriors 2\n", s.count);
        disc::add_extra(kSectors, std::move(file));
        return s;
    }();
    return stages;
}

}  // namespace

bool there() { return running() == Game::Xl && complete_edition() && stages().count == kEight; }

Now &now() {
    static Now n;
    return n;
}
std::vector<std::uint8_t> page_file(int stage) {
    std::vector<std::uint8_t> out;
    const std::uint32_t row = static_cast<std::uint32_t>(stage) * kFiles + kPage;
    if (static_cast<std::uint32_t>(stage) >= stages().count || !stages().places[row * 2 + 1]) return out;
    const std::uint32_t size = stages().places[row * 2 + 1];
    out.resize((size + 2047) / 2048 * 2048);
    if (!disc::read(kSectors + stages().places[row * 2], (size + 2047) / 2048, out.data())) out.clear();
    else out.resize(size);
    return out;
}

int stage() {
    static const int forced = [] { const char *v = std::getenv("DW4_DW2"); return v ? std::atoi(v) : -1; }();  // DW4_DW2=0 to 7: every battle is this one
    if (forced >= 0) return static_cast<std::uint32_t>(forced) < stages().count ? forced : -1;
    return now().on ? now().stage : -1;
}

int side() {  // DW2's side the player fights on
    static const int forced = [] { const char *v = std::getenv("DW4_DW2_SIDE"); return v ? std::atoi(v) : -1; }();
    return forced >= 0 ? forced : now().on ? now().side : 0;
}

// Eight officers of Dynasty Warriors 2 are not in this game. Others stand in for them (PEOPLE in mods/build_dw2_armies.py), and bear their names in that stage.
// The game paints the names of created officers into a sheet of its own in the card's memory, four beside one another, from number 0x160 on; the places from
// 0x184 on are free there. Its own routine (0x138C60) takes eight letters at most, so the letters are set here
namespace {
constexpr std::uint32_t kNewNames = 0x184, kNameTexts = own::kDw2.at + 0x1E00;
constexpr struct {
    std::uint8_t stage;
    std::uint16_t record;
    const char *name;
} kOthers[] = {{6, 234, "Huang Quan"}, {0, 57, "Lu Zhi"}, {0, 163, "Zhang Chao"}, {0, 247, "Liu Yan"}, {0, 162, "Zou Jing"}, {2, 148, "Liu Yan"}, {2, 99, "Han Xun"}, {3, 104, "Chen Dao"}};

void name_painted(const Cpu &c, std::uint32_t which, const char *name) {
    constexpr std::uint32_t kLetters = 0x300980, kWidths = 0x300600, kPaint = own::kDw2.at + 0x1800;  // 128 x 20, two dots a byte
    std::uint8_t ink[20][144]{};
    std::uint32_t along = 0;
    for (const char *s = name; *s && along < 120; ++s) {
        const std::uint32_t letter = static_cast<std::uint8_t>(*s) - 32u;
        for (std::uint32_t y = 0; y < 20; ++y)
            for (std::uint32_t x = 0; x < 16; ++x) ink[y][along + x] |= ld8(kLetters + letter * 160 + y * 8 + x / 2) >> (x & 1) * 4 & 15;
        const std::uint32_t wide = ld32(kWidths + letter * 4);
        along += wide + (wide < 16);
    }
    for (std::uint32_t y = 0; y < 20; ++y)
        for (std::uint32_t x = 0; x < 128; x += 2) st8(kPaint + y * 64 + x / 2, static_cast<std::uint8_t>(ink[y][x] | ink[y][x + 1] << 4));
    const std::uint32_t cell = kNewNames - 0x160 + which;
    Guest g(c);
    // where to, how wide that is, how its dots are kept (4 bits), then the place and the size
    const std::uint32_t args[] = {kPaint, 0x38C0, 8, 0x14, (cell & 3) * 128, (cell >> 2) * 20, 128, 20};
    for (int i = 0; i < 8; ++i) g.arg(i, args[i]);
    g.call(0x132F70);
}
void lend_names(const Cpu &c, int s) {
    for (std::uint32_t i = 0; i < std::size(kOthers); ++i) {
        if (kOthers[i].stage != s) continue;
        name_painted(c, i, kOthers[i].name);
        for (std::uint32_t k = 0; k <= std::strlen(kOthers[i].name); ++k) st8(kNameTexts + i * 16 + k, static_cast<std::uint8_t>(kOthers[i].name[k]));
        const std::uint32_t at = ld32(0x362678) + kOthers[i].record * 24, number = kNewNames + i;
        lend(at, static_cast<std::uint8_t>(number)), lend(at + 1, static_cast<std::uint8_t>(number >> 8));
    }
}
}  // namespace
// 0x145D80: the letters of the name a0
std::uint32_t name_text(Cpu &c) {
    const std::uint32_t i = c.r[4].w[0] - kNewNames;
    if (i >= std::size(kOthers)) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(kNameTexts + i * 16);
    return c.r[31].w[0] | kReturn;
}
void given_back() { give_back(); }

// The game wants the file `number`; back: who asks. While a stage of ours is played, the number of our file
bool file(const Cpu &c, std::uint32_t &number, std::uint32_t back) {
    if (back == kAsked[kBattle]) give_back();  // the first of a battle's files
    const int s = stage();
    if (s < 0) return false;
    if (back == kAsked[kBattle]) {
        lend_names(c, s);
        // snow and rain (kinds of air 2, 4, 5, 9, 10) bring a fog of a grey day along, bit 0x20: under our skies it keeps the stage's colour
        for (const std::uint32_t k : {2u, 4u, 5u, 9u, 10u}) lend(0x31BF08 + k * 0x80, static_cast<std::uint8_t>(ld8(0x31BF08 + k * 0x80) & ~0x20));
        // 0x200 the sun, 0x400 + 0x800 moon and stars, nothing in the storm of Chi Bi; the last digit: where it stands
        static constexpr std::uint16_t kSkies[] = {0x201, 0x201, 0xC01, 0x201, 0x001, 0x201, 0xC01, 0xC01};
        const std::uint32_t at = kHeaven + ld8(kStageByte) * 2;
        lend(at, static_cast<std::uint8_t>(kSkies[s])), lend(at + 1, static_cast<std::uint8_t>(kSkies[s] >> 8));
    }
    if (back == kAsked[kBattle])
        for (std::uint32_t i = 0; i < 4; ++i) lend(kCornerMap + ld8(kStageByte) * 4 + i, i < 2 ? 0 : 160);
    const bool small = back == 0x2484C0;
    for (std::uint32_t k = small ? kBrief : 0; k < (small ? kFiles : std::size(kAsked)); ++k) {
        if (!small && back != kAsked[k]) continue;
        const std::uint32_t asked = k;
        if (side() == 1) k = k == 2 ? 7 : k == 4 ? 8 : k == kBattle ? 9 : k;
        const std::uint32_t row = static_cast<std::uint32_t>(s) * kFiles + k, sector = stages().places[row * 2], size = stages().places[row * 2 + 1];
        if (!size) return false;
        const std::uint32_t at = kTable + row * 8;
        st32(at, kSectors + sector), st32(at + 4, size);
        std::fprintf(stderr, "[dw2] stage %d: file %u in the place of %u, %u bytes\n", s, k, number, size);
        if (asked == kRoads) {  // how many states its gates can be in: the game asks a table for that, by the number of the stage it believes to be in
            std::uint32_t head[2]{};
            std::uint8_t first[2048]{};
            if (disc::read(kSectors + sector, 1, first)) std::memcpy(head, first, sizeof head);
            lend(kStates + ld8(kStageByte), static_cast<std::uint8_t>(head[1]));
        }
        number = (at - kGameTable) / 8;
        return true;
    }
    return false;
}

// The sky is one part of an archive with all of them: a0 the archive, a1 the first sector, a2 how many
bool sky(Cpu &c) {  // 0x130930
    std::uint32_t number = c.r[4].w[0];
    if (!file(c, number, c.r[31].w[0])) return false;
    c.r[4].sd[0] = static_cast<std::int32_t>(number), c.r[5].sd[0] = 0;
    return true;
}

// DW4_DW2_GROUND=<x>:<z>[:<from which height>], for tests: how high the game finds the ground there, at the beginning and every 200 pictures
void ground_said(const Cpu &c) {
    // DW4_DW2_FLOORS=<file>, lines "x y z": where a floor should be (runs/dw2floors.py); each is asked from a little above it
    if (static const char *floors = std::getenv("DW4_DW2_FLOORS"); floors && stage() >= 0)
        if (std::FILE *f = std::fopen(floors, "rb")) {
            float p[3];
            int asked = 0, gone = 0;
            while (std::fscanf(f, "%f %f %f", &p[0], &p[1], &p[2]) == 3) {
                Guest h(c);
                const std::uint32_t place = h.scratch;
                const float from[] = {p[0], p[1] - 60, p[2], 1.0f};
                for (std::uint32_t i = 0; i < 4; ++i) st32(place + 4 * i, std::bit_cast<std::uint32_t>(from[i]));
                h.arg(0, place);
                h.call(0x136160);
                const float found = std::bit_cast<float>(h.w.f[0]);
                ++asked;
                if (found > p[1] + 40) ++gone, std::fprintf(stderr, "[floors] none at %.0f %.0f %.0f, the ground there is %.0f\n", static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2]), static_cast<double>(found));
            }
            std::fclose(f);
            std::fprintf(stderr, "[floors] stage %d: %d asked, %d not there\n", stage(), asked, gone);
        }
    // DW4_DW2_WALLS=<file>, lines "x z ux uz half across y": a wall as a rectangle on the ground (middle, the way it runs, half its length and half its thickness). A walker (50 wide) and a
    // rider (150) go at it step by step, each step asked of the game (0x134500), from both sides, straight and aslant, slowly and fast; who gets into it is written down (runs/dw2walls.sh)
    if (static const char *walls = std::getenv("DW4_DW2_WALLS"); walls && stage() >= 0)
        if (std::FILE *f = std::fopen(walls, "rb")) {
            float x, z, ux, uz, half, across, y;
            int asked = 0, in = 0;
            while (std::fscanf(f, "%f %f %f %f %f %f %f", &x, &z, &ux, &uz, &half, &across, &y) == 7)
                for (int rides = 0; rides < 2; ++rides)
                    for (const float side : {1.0f, -1.0f})
                        for (const float along : {-0.8f, 0.0f, 0.8f})
                            for (const float slant : {-1.2f, 0.0f, 1.2f})
                                for (const float pace : {12.0f, 45.0f}) {
                                    const float wide = rides ? 150.0f : 50.0f, start = across + wide + 60, size = std::hypot(1.0f, slant);
                                    const float dx = (-uz * side + ux * slant) / size * -pace, dz = (ux * side + uz * slant) / size * -pace;
                                    float at[4] = {x + ux * half * along - uz * side * start, y, z + uz * half * along + ux * side * start, 1};
                                    const float from[2] = {at[0], at[2]};
                                    ++asked;
                                    for (float gone = 0; gone < start + across + 200; gone += pace) {
                                        Guest h(c);
                                        const std::uint32_t was = h.scratch, to = was + 16, out = was + 32, kind = was + 48;
                                        const float next[4] = {at[0] + dx, y, at[2] + dz, 1};
                                        for (std::uint32_t i = 0; i < 4; ++i) st32(was + 4 * i, std::bit_cast<std::uint32_t>(at[i])), st32(to + 4 * i, std::bit_cast<std::uint32_t>(next[i]));
                                        h.w.f[12] = std::bit_cast<std::uint32_t>(wide);
                                        h.arg(0, was), h.arg(1, to), h.arg(2, 1), h.arg(3, static_cast<std::uint32_t>(rides)), h.arg(4, out), h.arg(5, kind);
                                        const bool hits = h.call(0x134500) != 0;
                                        for (std::uint32_t i = 0; i < 4; i += 2) at[i] = hits ? std::bit_cast<float>(ld32(out + 4 * i)) : next[i];
                                        static const char *one = std::getenv("DW4_DW2_WALK");  // "x:z": the walks that begin there, step by step
                                        float ox = 0, oz = 0;
                                        if (one && std::sscanf(one, "%f:%f", &ox, &oz) == 2 && std::fabs(from[0] - ox) < 1 && std::fabs(from[1] - oz) < 1) {
                                            Guest k(c);
                                            const std::uint32_t a = k.scratch, b = a + 16, where = a + 32, way = a + 48;
                                            const float ahead[4] = {next[0] + dx / pace * wide, y, next[2] + dz / pace * wide, 1};
                                            for (std::uint32_t i = 0; i < 4; ++i) st32(a + 4 * i, std::bit_cast<std::uint32_t>(next[i])), st32(b + 4 * i, std::bit_cast<std::uint32_t>(ahead[i]));
                                            k.arg(0, a), k.arg(1, b), k.arg(2, where), k.arg(3, way), k.arg(4, 0);
                                            const std::uint32_t found = k.call(0x135BB0);
                                            const auto f = [](std::uint32_t q) { return static_cast<double>(std::bit_cast<float>(ld32(q))); };
                                            std::fprintf(stderr, "[walk] by %.0f %.0f: to %.0f %.0f, %s, kind %u, is at %.0f %.0f; ahead %u at %.0f %.0f %.0f way %.2f %.2f %.2f\n", static_cast<double>(dx), static_cast<double>(dz), static_cast<double>(next[0]), static_cast<double>(next[2]), hits ? "stopped" : "free", 0u, static_cast<double>(at[0]), static_cast<double>(at[2]), found, f(where), f(where + 4), f(where + 8), f(way), f(way + 4), f(way + 8));
                                        }
                                        const float px = at[0] - x, pz = at[2] - z;
                                        if (std::fabs(px * ux + pz * uz) < half && std::fabs(px * -uz + pz * ux) < across - 40) {
                                            ++in;
                                            std::fprintf(stderr, "[walls] %s from %.0f %.0f by %.0f %.0f gets in at %.0f %.0f\n", rides ? "rider" : "walker", static_cast<double>(from[0]), static_cast<double>(from[1]), static_cast<double>(dx), static_cast<double>(dz), static_cast<double>(at[0]), static_cast<double>(at[2]));
                                            break;
                                        }
                                    }
                                }
            std::fclose(f);
            std::fprintf(stderr, "[walls] stage %d: %d walks, %d got in\n", stage(), asked, in);
        }
    // DW4_DW2_RAYS=x:y:z:x:y:z+...: what each of these ways meets first
    for (const char *one = std::getenv("DW4_DW2_RAYS"); one && stage() >= 0; one = std::strchr(one, '+')) {
        if (*one == '+') ++one;
        float v[6];
        if (std::sscanf(one, "%f:%f:%f:%f:%f:%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) break;
        Guest k(c);
        const std::uint32_t a = k.scratch;
        for (std::uint32_t i = 0; i < 8; ++i) st32(a + 4 * i, std::bit_cast<std::uint32_t>(i % 4 == 3 ? 1.0f : v[i / 4 * 3 + i % 4]));
        k.arg(0, a), k.arg(1, a + 16), k.arg(2, a + 32), k.arg(3, a + 48), k.arg(4, 0);
        const std::uint32_t found = k.call(0x135BB0);
        const auto f = [](std::uint32_t q) { return static_cast<double>(std::bit_cast<float>(ld32(q))); };
        std::fprintf(stderr, "[ray] %.0f %.0f %.0f to %.0f %.0f %.0f: %s %.0f %.0f %.0f way %.2f %.2f %.2f\n", static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2]), static_cast<double>(v[3]), static_cast<double>(v[4]), static_cast<double>(v[5]), found ? "meets" : "nothing", f(a + 32), f(a + 36), f(a + 40), f(a + 48), f(a + 52), f(a + 56));
    }
    static const char *at = std::getenv("DW4_DW2_GROUND");
    if (!at || stage() < 0) return;
    float x = 0, z = 0, from = -2030;
    std::sscanf(at, "%f:%f:%f", &x, &z, &from);
    for (const float y : {-12000.0f, from}) {
        Guest h(c);
        const std::uint32_t place = h.scratch;
        std::uint32_t word = place;
        for (const float v : {x, y, z, 1.0f}) st32(word, std::bit_cast<std::uint32_t>(v)), word += 4;
        h.arg(0, place);
        h.call(0x136160);
        std::fprintf(stderr, "[dw2] %llu: the ground at %.0f %.0f from %.0f: %.0f\n", static_cast<unsigned long long>(frame_count()), static_cast<double>(x), static_cast<double>(z), static_cast<double>(y), static_cast<double>(h.result()));
    }
}

// The battle begins. In a stage of the game its opening scene lets the picture come out of the dark; ours have no scenes
std::uint32_t begins(Cpu &c) {  // 0x17B7B0
    if (stage() < 0) return 0;
    Guest g(c);
    g.arg(0, 0), g.arg(1, 20), g.arg(2, 0);
    g.call(0x1AE130);
    ground_said(c);
    return 0;
}

// DW4_DW2_ASK=<picture>:<x>:<z>:<x>:<z>+..., for tests: at that picture all gates open; before and after it is told every 100 pictures whether something is in the way from one place to the other
void asks_the_way(const Cpu &c) {
    static const char *spec = std::getenv("DW4_DW2_ASK");
    static std::uint64_t last = 0;
    if (!spec || stage() < 0 || (last && frame_count() < last + 100)) return;
    last = frame_count();
    const std::uint64_t at = std::strtoull(spec, nullptr, 10);
    if (static bool opened = false; frame_count() >= at && !opened) {
        opened = true;
        const std::uint32_t events = ld16(ld32((c.r[28].w[0]) - 0x7650) + 8) - 1u;
        for (std::uint32_t e = 0; e < events; e += 3) {
            Guest g(c);
            g.arg(0, e);
            g.call(0x1F7C00);
        }
        std::fprintf(stderr, "[ask] %u gates open\n", events / 3);
    }
    std::fprintf(stderr, "[ask] frame %llu:", static_cast<unsigned long long>(last));
    for (const char *one = std::strchr(spec, ':'); one; one = std::strchr(one, '+')) {
        float v[4];
        if (std::sscanf(++one, "%f:%f:%f:%f", &v[0], &v[1], &v[2], &v[3]) != 4) break;
        Guest g(c);
        const std::uint32_t a = g.scratch;
        for (std::uint32_t i = 0; i < 8; ++i) st32(a + 4 * i, 0);
        for (std::uint32_t i = 0; i < 4; ++i) st32(a + 8 * i, std::bit_cast<std::uint32_t>(v[i]));
        g.arg(0, a), g.arg(1, a + 16);
        std::fprintf(stderr, " %.0f %.0f to %.0f %.0f %s;", static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2]), static_cast<double>(v[3]), g.call(0x133E00) ? "in the way" : "free");
    }
    std::fputc('\n', stderr);
}

// A scene is to be shown (somebody of rank falls, a commander is beaten): not in ours, their places for the camera are those of another land
// XL 0x1D9AA8: somebody who is no player has made his step; a2 says whether the lines nobody gets over (part 9) hold him: in the game only who has been beaten, the armies of its lands never
// come near them. In ours they stood in the moats and on the water, up to 1.25: there the lines hold everybody
std::uint32_t lines_hold(Cpu &c) {
    static const bool off = std::getenv("DW4_DW2_NO_LINES") != nullptr;  // for tests: as it was
    asks_the_way(c);
    if (stage() >= 0 && !off) c.r[6].sd[0] = 1;
    return 0;
}

std::uint32_t scene(Cpu &c) { return stage() < 0 ? 0 : c.r[31].w[0] | kReturn; }  // 0x20B2D0

// Somebody's blow meets a thing: a0 the thing. A box or a pot of ours breaks: it is gone, one hears it, and what was in it lies there. (The game's own way
// asks for the pieces it falls into, and there are none.)
std::uint32_t thing_hit(Cpu &c) {  // 0x1B1E40
    const std::uint32_t thing = c.r[4].w[0], kind = ld32(thing + 0x24), piece = thing + 0x30;
    if (stage() < 0 || (kind != 1 && kind != 42)) return 0;
    if (!(ld32(thing + 0x28) & 1)) {
        st32(piece + 0x88, (ld32(piece + 0x88) & ~0x800000u) | 0x8000000u), st32(thing + 0x28, ld32(thing + 0x28) | 1);
        Guest sound(c);
        sound.arg(0, 3), sound.arg(1, kind == 1 ? 0x17 : 0x18), sound.arg(2, 0x7F), sound.arg(3, 0x40), sound.arg(4, 0x3C);
        sound.call(0x199690);
        if (const std::uint32_t item = ld32(thing + 0x28) >> 2; item < 55) {
            Guest g(c);
            for (std::uint32_t i = 0; i < 16; i += 4) st32(g.scratch + i, ld32(piece + 0x60 + i));
            g.arg(0, item), g.arg(1, g.scratch), g.arg(2, 6000), g.arg(3, 0xFF);
            g.call(0x1B8110);
        }
    }
    return c.r[31].w[0] | kReturn;
}

}  // namespace dw4ce::dw2
