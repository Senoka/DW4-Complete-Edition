// Dynasty Warriors 4 Complete Edition: the raised limits in Empires' program (SLUS_209.38).
//
// The program stays as it is on the disc. native/mods/build_emp.py has its instructions changed while it is translated: numbers that stand for a
// limit have a variable added to them (enum Var, all 0 in the original), and a few instructions are other ones while a flag is set (enum Flag).
// What needs new code is a hook here; the table of the hooks is in dw4ce_empires.cpp. dw4ce.cpp has the same for Xtreme Legends.

#include "dw4ce.hpp"
#include "dw4ce_empires.hpp"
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

namespace dw4ce::empires {

using namespace ps2;

#define ENTER(address) address##u

namespace {

constexpr std::uint32_t kReturn = 1u;
float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }
void stf(std::uint32_t a, float v) { st32(a, std::bit_cast<std::uint32_t>(v)); }

// ---------------------------------------------------------------- the variables
//
// build_emp.py reads these two lists.
enum Var : std::uint32_t {
    Models, FreedModels, FreedRecord, LastRecord, LastSlot, NoModel,                       // drawn models
    People, TableAt, MembersAt, NodesAt,                                                   // people of a battle
    List, ListCount, ListShift, ListAt,                                                    // who is near enough to be drawn
    FrameDown, FrameUp, FrameFlags, FrameModels, BarsAt, BarsView, BarsFlag, BarsSecond,   // buffers with a place for each model
    PoolAt, Lights, RoomSideTwo, RoomSide, RoomTwo, Room,
    RanksA, RanksB, Places, PlacesMarching, LineSquads, LinePeople, BufferA, BufferB,
    StylesAt, BodiesAt, Officers                                                           // the characters of Samurai Warriors (dw4ce_empires_samurai.cpp)
};
enum Flag : std::uint32_t { Large, Crowded, Samurai };
constexpr std::uint32_t kVars = 0x7C00, kFlags = kVars + 0x1C0, kSize = kVars + 0x1F0;  // kSize: 1 for a battle with the larger tables

void set(Var v, std::uint32_t value) { st32(kVars + v * 4, value); }
void set(Flag f, bool on) { st16(kFlags + f * 2, on); }

// ---------------------------------------------------------------- larger tables
//
// The original has places for 28 soldiers, 10 officers, 6 horses and 6 others to be drawn, and for 128 people and 40 horses in the battle. The
// larger tables have 384 for soldiers and 416 for people, and a battle keeps the tables it started with.
constexpr std::uint32_t kSoldiers = 384, kFewSoldiers = 28, kMore = kSoldiers - kFewSoldiers, kModels = 50 + kMore, kPeople = 416, kHorses = 40;
constexpr std::uint32_t kNoModel = 511, kRecordSize = 0x40, kSlotSize = 0x3A0, kListSize = 512;
constexpr std::uint32_t kHeap = 0x2000000, kHeapEnd = 0x3200000;  // what the models need beside their tables; behind it the ones with fewer triangles (dw4ce_models.cpp)
constexpr std::uint32_t kBars = 0x3F00000, kPool = 0x4000000, kFormation = 0x6200000, kBufferA = 0x6400000, kBufferB = 0x6C00000, kCells = 0x7500000;
constexpr std::uint32_t kTable = 0x7700000, kMembers = 0x7748000, kNodes = 0x7750000, kRecords = 0x7758000, kLists = 0x77C8000;
constexpr std::uint32_t kBarSize = 0x1E0, kBarSize2 = 0x240;
static_assert(kTable + (kPeople + kHorses) * kCharacterSize <= kMembers && kMembers + kPeople * kMemberSize <= kNodes && kNodes + kPeople * 0x18 <= kRecords);
static_assert(kRecords + kModels * kRecordSize <= kRecords + 0x10000 && kRecords + (kModels / 64) * 0x10000 + kModels * kRecordSize <= kLists);
static_assert((kPeople + kHorses) % 8 == 0 && kNoModel < kNumbers && kModels < kNoModel);

constexpr std::uint32_t kAllowed = 0x3C7E58;           // how many soldiers a view may show: 24, 13 with two players
constexpr std::uint32_t kSlots = 0x3C84C0, kRecordsAt = 0x3C84C8;  // the tables of the models, 0 while there are none

std::uint32_t g_allowed = 0;       // what was written to kAllowed
std::uint32_t g_heap = kHeap;      // from where the models' memory is handed out next

bool large_tables() { return ld32(kSize) == 1; }

void use_tables(bool large) {
    const auto to = [&](Var v, std::uint32_t change) { set(v, large ? change : 0); };
    to(Models, kMore), to(LastRecord, kMore * kRecordSize), to(LastSlot, kMore * kSlotSize), to(NoModel, kNoModel - 0x64);
    to(People, kPeople - 128), to(TableAt, kTable - 0x5C0360), to(MembersAt, kMembers - 0x5181F0), to(NodesAt, kNodes - 0x517590);
    to(List, kListSize - 0x40), to(ListCount, (kListSize - 0x40) * 8), to(ListShift, 3), to(ListAt, kLists - 0x5E2640);
    const std::uint32_t flags = (kModels + 15) & ~15u, second = 0xA0 + flags, list = second + flags, frame = (list + kModels * 4 + 63) & ~63u;
    to(FrameDown, 0u - (frame - 0x1F0)), to(FrameUp, frame - 0x1F0), to(FrameFlags, second - 0xE0), to(FrameModels, list - 0x120);
    const std::uint32_t bars = kSoldiers * (kBarSize + kBarSize2);
    to(BarsAt, kBars - 0x56AD80), to(BarsSecond, kSoldiers * kBarSize - 0x3480), to(BarsFlag, bars - 0x7380), to(BarsView, bars + 16 - 0x7390);
    to(PoolAt, kPool - 0x51A7F0), to(Lights, 512 - 128);
    st32(kSize, large);
}

bool wants_large() {
    static const bool forced = [] { const char *v = std::getenv("DW4_TABLES"); return v && std::atoi(v) == 2; }();
    return settings().troops > 24 || settings().squad > 0 || forced;
}

}  // namespace

// For each player: are names and life bars shown? The word lies behind the bars, so it is elsewhere with the large tables. (Up to 1.22's ninth package the old place was written with them as
// well: NAMES AND LIFE did nothing in Empires with more soldiers.)
std::uint32_t bars_shown(std::uint32_t player) {
    constexpr std::uint32_t bars = kSoldiers * (kBarSize + kBarSize2);
    return large_tables() ? kBars + player * (bars + 16) + bars : 0x56AD80 + player * 0x7390 + 0x7380;
}

// 0x16E7F0: a battle begins with the tables of its people; the models come later. A battle that is started again keeps its models, and then the
// size cannot change.
std::uint32_t tables_made(Cpu &) {
    far_models::forget();
    objects::forget();
    playlog::battle_made();
    if (!ld32(kSlots) && !ld32(kRecordsAt)) {
        const bool large = wants_large();
        use_tables(large);
        std::memset(g_ram + kWidePages, 0, kWideCount - kWidePages + 4); std::memset(g_ram + kWidePagesMore, 0, kWidePagesMoreSize);
        if (large) std::memset(g_ram + kTable, 0, kLists - kTable);
        std::fprintf(stderr, "[battle] Empires: tables for %u drawn, %u people (frame %llu)\n", large ? kSoldiers : kFewSoldiers, large ? kPeople : 128u, static_cast<unsigned long long>(frame_count()));
    }
    return 0;
}

// 0x12E830: memory for the models. What the larger tables need is not in the console's memory. a0 the alignment, a1 the size
std::uint32_t memory_wanted(Cpu &c) {
    const std::uint32_t back = c.r[31].w[0];
    const bool records = back == 0x1CD854, slots = back == 0x1CC188 || back == 0x1CC26C || back == 0x1CC30C;
    const bool parts = back == 0x1CD8C4 || back == 0x1CD8FC || back == 0x1CD9CC || back == 0x1CD9E8;
    if (!records && !slots && !parts) return reserve::wanted(c);
    if (records) set(FreedModels, large_tables() ? kMore : 0), set(FreedRecord, large_tables() ? kMore * kRecordSize : 0);
    if (!large_tables()) return reserve::wanted(c);
    if (back == 0x1CC188) g_heap = kHeap;  // the first of them
    std::uint32_t at = kRecords;
    if (!records) {
        const std::uint32_t size = back == 0x1CC188 || back == 0x1CC26C ? kModels * kSlotSize : c.r[5].w[0];
        at = g_heap, g_heap += (size + 63) & ~63u;
        if (g_heap > kHeapEnd) {
            g_heap -= (size + 63) & ~63u;
            at = reserve::take(size, 64);
        }
    }
    c.r[2].sd[0] = static_cast<std::int32_t>(at);
    return kReturn | back;
}
// 0x12E700: and given back
std::uint32_t memory_freed(Cpu &c) {
    if (const std::uint32_t back = reserve::freed(c)) return back;
    return c.r[4].w[0] >= kHeap && c.r[4].w[0] < kRamSize ? kReturn | c.r[31].w[0] : 0;
}

// 0x169424: the list of free members is made. s1 the number, s0 the node. 255 means nobody, and 256 has the low byte of the first player.
std::uint32_t member_made(Cpu &c) {
    const std::uint32_t i = c.r[17].w[0], node = c.r[16].w[0], member = kMembers + i * kMemberSize;
    if (!large_tables() || i < 255 || i > 256) return 0;
    st8_wide(member + 9, i == kNobody ? 0 : i);  // no record may look like the one of nobody
    st32(node + 0x10, member);
    st8_wide(node + 0x14, i);
    return ENTER(0x169464);
}

// Whom a model touches: one bit for each other model in the record at +0x20. With more than 64 models the further words are 0x10000 apart. The
// original shifts by the low five bits of the number only, which stays as it is with its own tables.
namespace {
void forget_pairs(std::uint32_t record) {
    if (large_tables())
        for (std::uint32_t k = 1; k * 64 < kModels; ++k) st64(record + 0x20 + k * 0x10000, 0);
}
}
std::uint32_t pair_read(Cpu &c) {  // 0x1B8074: s3 the record, s1 the other's number, a0 the mask, s4 its bit
    if (!large_tables()) return 0;
    const std::uint32_t i = c.r[17].w[0];
    c.r[4].d[0] = ld64(c.r[19].w[0] + 0x20 + (i >> 6) * 0x10000);
    c.r[20].d[0] = 1ull << (i & 63);
    return ENTER(0x1B807C);
}
std::uint32_t pair_noted(Cpu &c) {  // 0x1B8210
    if (!large_tables()) return 0;
    const std::uint32_t i = c.r[17].w[0], at = c.r[19].w[0] + 0x20 + (i >> 6) * 0x10000;
    st64(at, ld64(at) | 1ull << (i & 63));
    c.r[2].sd[0] = 0x20000000;
    return ENTER(0x1B8228);
}
std::uint32_t pairs_cleared_s3(Cpu &c) { return forget_pairs(c.r[19].w[0]), 0; }
std::uint32_t pairs_cleared_s4(Cpu &c) { return forget_pairs(c.r[20].w[0]), 0; }

// ---------------------------------------------------------------- how far one sees
namespace {

constexpr std::uint32_t kFog = 0x508F1C, kFogSize = 0x24;  // for each view: how far one sees; the word before is where the fog begins
constexpr std::uint32_t kView = 0x4C01F0, kPicture = 0x4C0670, kPicture2 = 0x4C07F0, kPicture3 = 0x4C0970;  // the matrices of each view
constexpr std::uint32_t kDrawn = 0x565CC0, kDrawn2 = 0x565D00;  // and of the one being drawn

float level_view() { return static_cast<float>(settings().level_view); }

// Depth is counted up to where one sees: with more of it the last column of these matrices changes
struct Depth {
    float scale, shift, a, b;
    explicit Depth(std::uint32_t view) {
        const float far = ldf(kFog + view * kFogSize) * level_view() + 1000.0f, near = 64.0f, below = far - near;
        scale = (far + near) / below, shift = far * -2.0f * near / below;
        a = ldf(kView + view * 64 + 0x28), b = ldf(kView + view * 64 + 0x38);
    }
    void plain(std::uint32_t m) const {
        for (std::uint32_t r = 0; r < 4; ++r) stf(m + r * 16 + 8, ldf(m + r * 16 + 12) * scale + (r == 3 ? shift : 0.0f));
    }
    void mixed(std::uint32_t m) const {  // a and b nearly cancel each other, so with more digits
        for (std::uint32_t r = 0; r < 4; ++r) {
            const double w = ldf(m + r * 16 + 12);
            stf(m + r * 16 + 8, static_cast<float>((w * scale + (r == 3 ? shift : 0.0f)) * a + w * b));
        }
    }
};

struct {
    std::uint32_t at = 0, begins = 0, ends = 0;
} g_fog;  // the original numbers while the fog is made with others

}  // namespace

// 0x156580: how far one sees in the view a0
std::uint32_t far_asked(Cpu &c) {
    const std::uint32_t back = c.r[31].w[0];
    const bool soldiers = back == 0x1CB098 || back == 0x1CB208;
    if (float far; back == 0x188D8C && steady::land_far(c.r[4].w[0], far)) return c.f[0] = std::bit_cast<std::uint32_t>(far), kReturn | back;
    if (soldiers) {  // who is drawn already stays longer than somebody new comes: 0x1CC9B8 to 0x1CCB3C ask for the new ones
        const std::uint32_t stack = c.r[29].w[0], asked = ld32(stack + 0x30);
        if (back == 0x1CB098 ? steady::person_far(c, c.r[4].w[0], stack + 0x50, true) : steady::person_far(c, c.r[4].w[0], stack + 0x40, asked < 0x1CC980 || asked > 0x1CCB80)) return kReturn | back;
    }
    const bool level = back == 0x188D8C || back == 0x190FA4 || back == 0x21AF24 || back == 0x21B004 || back == 0x21B270 || back == 0x21BF98;
    const float more = soldiers ? static_cast<float>(people_view()) : level ? level_view() : 1.0f;
    if (more <= 1.0f) return 0;
    c.f[0] = std::bit_cast<std::uint32_t>(ldf(kFog + c.r[4].w[0] * kFogSize) * more);
    return kReturn | back;
}
// 0x1565A0, called by 0x12CCD4 only: the fog of the view a0 is made
std::uint32_t fog_begins(Cpu &c) {
    if (static const char *end = std::getenv("DW4_FOG_END"); end && ldf(kFog + c.r[4].w[0] * kFogSize) > static_cast<float>(std::atof(end)))  // tests: the fog is complete there already
        stf(kFog + c.r[4].w[0] * kFogSize - 4, static_cast<float>(std::atof(end)) * 0.27f), stf(kFog + c.r[4].w[0] * kFogSize, static_cast<float>(std::atof(end)));
    steady::view_begins(c.r[4].w[0]);
    if (level_view() <= 1.0f) return 0;
    g_fog.at = kFog + c.r[4].w[0] * kFogSize, g_fog.begins = ld32(g_fog.at - 4), g_fog.ends = ld32(g_fog.at);
    stf(g_fog.at - 4, ldf(g_fog.at - 4) * level_view()), stf(g_fog.at, ldf(g_fog.at) * level_view());
    return 0;
}
std::uint32_t fog_ends(Cpu &) {  // 0x12CCDC, behind that call
    if (g_fog.at) st32(g_fog.at - 4, g_fog.begins), st32(g_fog.at, g_fog.ends), g_fog.at = 0;
    return 0;
}
// 0x188B98: the matrices of the view s1 have been copied for drawing the level
std::uint32_t level_matrices(Cpu &c) {
    camera::land(c.r[17].w[0], kDrawn2, 0x565C80);
    if (level_view() <= 1.0f) return 0;
    const Depth depth(c.r[17].w[0]);
    depth.plain(kDrawn), depth.plain(kDrawn2);
    return 0;
}
// 0x139724: the matrices of the view s0 are about to be made
std::uint32_t camera_about(Cpu &c) { return camera::raise(c, c.r[16].w[0]), 0; }
// 0x13972C: they have been made
std::uint32_t camera_matrices(Cpu &c) {
    const std::uint32_t view = c.r[16].w[0];
    if (level_view() > 1.0f) {
        const Depth depth(view);
        depth.mixed(kPicture3 + view * 64), depth.plain(kPicture2 + view * 64), depth.plain(kPicture + view * 64);
    }
    camera::view_made(c, view);
    return 0;
}
// The pieces of the level in the picture are collected in the 16 KB beside the processor, which are too few for a longer view
std::uint32_t cells_begin(Cpu &c) {  // 0x1884A0: a3 the first of the two lists' places
    if (level_view() > 1.0f) c.r[7].sd[0] = static_cast<std::int32_t>(c.r[7].w[0] - 0x70000000u + kCells);
    return 0;
}
std::uint32_t cells_row(Cpu &c) {  // 0x1885A4, 0x1885D4, 0x1885F8: a row is made, and compared with the one before it
    if (level_view() > 1.0f)
        for (int r = 4; r <= 6; ++r)
            if (c.r[r].w[0] == 0x70000000u) c.r[r].sd[0] = kCells;
    return 0;
}
// 0x12EA00: the two buffers for the drawing commands of a frame, 460 KB each in the original
std::uint32_t buffers_made(Cpu &) { return set(BufferA, kBufferA - 0x3D2800), set(BufferB, kBufferB - 0x443000), 0; }

// ---------------------------------------------------------------- squads

// f1: how far from the player, squared, squads are made and kept
std::uint32_t squad_radius(Cpu &c) {
    const float more = static_cast<float>(settings().troop_view);
    if (more > 1.0f) c.f[1] = std::bit_cast<std::uint32_t>(std::bit_cast<float>(c.f[1]) * more * more);
    return 0;
}

// 0x1403F8: how many people a squad has. v0 the plan it is made by; only ordinary squads of soldiers get more.
std::uint32_t squad_people(Cpu &c) {
    if (settings().squad <= 0) return 0;
    const std::uint32_t plan = c.r[2].w[0];
    const int number = ld8(plan + 6), type = ld8(plan + 7), group = ld8(plan + 8);
    if ((type != 6 && type != 7) || group < 1 || group > 3 || number < 2 || number > 5) return 0;
    c.r[2].sd[0] = settings().squad;
    return kReturn | c.r[31].w[0];
}

// 0x1686AC: the people of a squad are made. s6 how many; all of them or none, or it stays without some of them.
std::uint32_t squad_made(Cpu &c) {
    if (settings().squad <= 0) return 0;
    std::uint32_t free = 0;
    for (std::uint32_t node = ld32(kFreeMembers); node != kFreeMembers && node && free < c.r[22].w[0]; node = ld32(node)) ++free;
    return free < c.r[22].w[0] ? ENTER(0x168D4C) : 0;
}

namespace {

// Where twenty people stand, by their rank: at a halt, and on the march. The first nine and seven of them are the original's; the rest are the
// owner's, except for four that the original's five people never use.
void write_formation() {
    constexpr float stand[32][2] = {{0, 0}, {75, 150}, {-75, 150}, {125, 50}, {-125, 50}, {225, 50}, {-225, 50}, {225, -150}, {-225, -150}, {100, -50}, {-100, -50},
                                    {0, -250}, {100, -250}, {-100, -250}, {200, -250}, {-200, -250}, {300, -250}, {-300, -250}, {50, -350}, {-50, -350}, {150, -350}, {-150, -350},
                                    {250, -350}, {-250, -350}, {350, -350}, {-350, -350}, {0, -450}, {100, -450}, {-100, -450}, {200, -450}, {-200, -450}, {300, -450}};
    constexpr float march[32][2] = {{0, 0}, {150, 0}, {-150, 0}, {300, 0}, {-300, 0}, {450, 0}, {-450, 0}, {225, -200}, {-225, -200}, {75, -200}, {-75, -200}, {375, -200}, {-375, -200},
                                    {0, -400}, {150, -400}, {-150, -400}, {300, -400}, {-300, -400}, {450, -400}, {-450, -400}, {75, -600}, {-75, -600}, {225, -600}, {-225, -600},
                                    {375, -600}, {-375, -600}, {0, -800}, {150, -800}, {-150, -800}, {300, -800}, {-300, -800}, {450, -800}};
    if (ldf(kFormation + 16) == stand[1][0] && ldf(kFormation + 0x1010) == march[1][0]) return;
    for (std::uint32_t i = 0; i < 32; ++i) {
        const std::uint32_t a = kFormation + i * 16, b = kFormation + 0x1000 + i * 16;
        stf(a, stand[i][0]), stf(a + 4, 0), stf(a + 8, stand[i][1]), stf(a + 12, 0);
        stf(b, march[i][0]), stf(b + 4, 0), stf(b + 8, march[i][1]), stf(b + 12, 0);
    }
    // in which row and column a rank is, by which the game decides who follows whom
    constexpr std::int32_t b[24] = {4, 5, 3, 6, 2, 7, 1, 8, 0, 5, 3, 4, 6, 2, 8, 0, 9, -1, 5, 3, 7, 1, 8, 0}, a[24] = {4, 3, 5, 2, 6, 1, 7, 0, 8, 3, 5, 4, 2, 6, 0, 8, -1, 9, 3, 5, 1, 7, 0, 8};
    for (std::uint32_t i = 0; i < 24; ++i) st32(kFormation + 0x2000 + i * 4, static_cast<std::uint32_t>(b[i])), st32(kFormation + 0x2100 + i * 4, static_cast<std::uint32_t>(a[i]));
}

}  // namespace

// How many soldiers a view may show. The game writes its own number when it makes the models, and others in a few scenes, which stay.
static void allow_soldiers() {
    const bool two = ld32(kFlagsWord) & kTwoPlayers;
    const std::uint32_t own = two ? 13 : 24, most = large_tables() ? kSoldiers : kFewSoldiers;
    const std::uint32_t troops = static_cast<std::uint32_t>(settings().troops);
    if (ld32(kAllowed) == own || (g_allowed && ld32(kAllowed) == g_allowed)) {
        g_allowed = troops > 24 ? std::min(two ? troops / 2 + 1 : troops, most) : own;
        st32(kAllowed, g_allowed);
    }
}

std::uint32_t first_member() { return large_tables() ? kMembers : 0x5181F0; }
std::uint32_t most_people() { return large_tables() ? kPeople : 128; }
std::uint32_t people_room(bool two, bool both) { return both ? (two ? 0x50u + ld32(kVars + RoomTwo * 4) : 0x80u + ld32(kVars + Room * 4)) : two ? 0x40u + ld32(kVars + RoomSideTwo * 4) : 0x60u + ld32(kVars + RoomSide * 4); }

void limits_every_frame() {
    const Settings &s = settings();
    const bool more = s.troops > 24, big = s.squad > 0, full = more || big || s.troop_view > 1, large = large_tables();
    set_sound_limiter(full);
    set_endless_crowd(full);
    allow_soldiers();
    // Only people in the picture take one of the places for drawing, so there are twice as many in the battle; without the larger tables all of
    // the original's 128 places may be used.
    const std::uint32_t room = large ? static_cast<std::uint32_t>(std::clamp(2 * s.troops + 20, 200, 404)) : 128;
    set(RoomSideTwo, full ? room * 104 / 200 - 0x40 : 0), set(RoomSide, full ? room - 0x60 : 0);
    set(RoomTwo, full ? room * 130 / 200 - 0x50 : 0), set(Room, full ? room - 0x80 : 0);
    if (big) write_formation();
    set(Places, big ? kFormation - 0x3B9570 : 0), set(PlacesMarching, big ? kFormation + 0x1000 - 0x3B9600 : 0);
    set(RanksB, big ? kFormation + 0x2000 - 0x3B7F80 : 0), set(RanksA, big ? kFormation + 0x2100 - 0x3B7FB0 : 0);
    set(Large, big), set(Crowded, s.crowded);
    set(LineSquads, s.crowded ? 0x70 : 0), set(LinePeople, big || s.crowded ? 0x7000 : 0);
}

void guest_tables(std::uint32_t styles, std::uint32_t bodies, std::uint32_t officers) { set(StylesAt, styles), set(BodiesAt, bodies), set(Officers, officers), set(Samurai, officers != 0); }

void limits_forget() { g_fog = {}, g_allowed = 0; }

}  // namespace dw4ce::empires
