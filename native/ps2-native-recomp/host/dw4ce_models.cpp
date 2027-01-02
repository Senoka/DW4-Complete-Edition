// Dynasty Warriors 4 Complete Edition: people far away are drawn with fewer triangles (see dw4ce.cpp for how hooks work).
//
// The game has one model per kind of soldier, some 1,300 triangles, and draws it in full even where the man is ten dots high. When a model is seen for the
// first time, a thread beside the game makes three copies of it with a half, a quarter and a seventh of the triangles (dw4ce_thin.cpp, about 12 ms). They
// go into memory the game does not know of, behind the console's own 32 MB, and people far enough away are drawn with them. The players and everybody near
// keep the model as it is.
//
// A model (0x80 bytes): +0x0C the list of its parts, +0x70 how many. A part (16 bytes): +4 quadwords, +8 address. A place in the list of people to
// draw: +8 the model, +0x398 whose. How far away he is comes from the matrix of the view: the place has a distance too (+0x396), but in the first
// picture of somebody new it is the number he was ranked by, thousands for a man right in front of the camera.
//
// From one copy to the next he changes softly: for a fifth of a second both are drawn, first the new one appearing over the old one, then the old one
// fading over the new one. The game itself can draw a person half transparent (+0x39E of his place, 0 to 128: somebody who disappears); the second body
// gets such a value of its own. For that his list of parts is a longer one for this picture: the parts of the first, his 15 quadwords of constants
// once more with the other transparency, his bones, the start of the program that reads both, the parts of the second, and the constants as they were.
//
// His weapon stays as it is (50 to 170 triangles, a third of what a man has at the far end) unless ANIMATION DETAIL is lower than usual: then it has copies too and follows his body.
//
// Tests: DW4_THIN=0 switches it off, DW4_THIN=1, 2 or 3 gives everybody but the players that copy. DW4_SOFT=0: from one to the next at once, as up to 1.9;
// DW4_SOFT=2: everybody far away twice with the same body, which must not be seen.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_thin.hpp"

#include "ps2/generated.hpp"
#include "ps2/between.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace dw4ce::far_models {

using namespace ps2;

namespace {

// Two halves used in turn: what a loaded state still has under way refers to the one it was saved with (the first word tells which)
constexpr std::uint32_t kRoom = 0x3200000, kHalf = 0x600000;
// At the end of each half: the lists of those who are changing, for four pictures in turn (the vector unit reads them one picture later)
constexpr std::uint32_t kLists = 4, kListRoom = 0x18000;
constexpr int kSoft = 12;  // pictures a change takes
constexpr int kMostSoft = 12;  // and how many may be changing at once: where a whole crowd does, nobody looks at a single one
constexpr std::uint32_t kConstants = 15, kParity = 0x70003FF0;
constexpr std::array kShares{0.5f, 0.25f, 0.14f};
constexpr std::array kWeaponShares{0.5f, 0.3f, 0.18f};  // a weapon has some hundred triangles
// From how far on a copy is used; the height of a man in the picture is about 146,000 lines (of 448) divided by this
constexpr std::array<float, 3> kFrom{1300, 2600, 5200};

struct Entry {
    std::uint32_t model = 0, list = 0, parts = 0;
    std::array<std::uint32_t, 8> looks{};  // from its first part, to notice when another model has come to the same place
    std::uint32_t address = 0, quads = 0;
    std::array<std::uint32_t, 3> copies{};  // where the game finds each copy; 0: not there
    bool ready = false;
};
struct Job {
    std::uint32_t generation = 0, model = 0;
    thin::Source source;
    std::vector<thin::Thin> made;
};
std::vector<Entry> g_entries;
std::uint32_t g_generation = 0, g_next = 0, g_end = 0;
std::array<std::uint32_t, 4> g_used{};

struct Last { std::uint32_t place = 0, owner = 0; int level = 0, from = 0, step = 0; std::uint64_t frame = 0; };  // step: of the change from `from` to `level`, 0: none
std::array<Last, 1024> g_last;
// Distance ahead of the camera = x, y, z times the first three plus the fourth; all zero when it is not a battle's view
std::array<float, 4> g_ahead{};
std::uint64_t g_list_frame = 0;
std::uint32_t g_list = 0, g_list_end = 0;
std::uint32_t g_soft = 0, g_soft_left_out = 0, g_weapons = 0;
int g_level = 0;  // the copy the one being drawn has: his weapon comes right behind him
int g_soft_now = 0, g_soft_before = 0;  // how many are changing in this picture and in the last one
std::uint64_t g_soft_frame = 0;

// The thread and what it shares with the game's
struct Workshop {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Job> wanted, finished;
    bool started = false;
};
Workshop &shop() {
    static Workshop *const s = new Workshop;  // never freed: the thread may still wait on it when the program ends
    return *s;
}

int mode() {
    static const int m = [] { const char *v = std::getenv("DW4_THIN"); return v ? std::atoi(v) : -1; }();
    return m;
}

bool mode_forced() { return mode() > 0; }

void work() {
    Workshop &s = shop();
    for (;;) {
        Job job;
        {
            std::unique_lock lock(s.mutex);
            s.wake.wait(lock, [&] { return !s.wanted.empty(); });
            job = std::move(s.wanted.front());
            s.wanted.pop_front();
        }
        job.made = thin::make(job.source, job.source.rigid ? kWeaponShares : kShares);
        if (static const bool say = std::getenv("DW4_COUNT") != nullptr; say && job.made.size() == 3) {
            std::uint32_t words = 0;
            for (const auto &p : job.source.parts) words += static_cast<std::uint32_t>(p.size() / 4);
            std::fprintf(stderr, "[thin] %s %X: %u triangles in %u quadwords; %u in %zu (%u corners), %u in %zu (%u), %u in %zu (%u)\n", job.source.rigid ? "weapon" : "body", job.model, thin::triangles_of(job.source), words, job.made[0].triangles,
                         job.made[0].words.size() / 4, job.made[0].corners, job.made[1].triangles, job.made[1].words.size() / 4, job.made[1].corners, job.made[2].triangles, job.made[2].words.size() / 4, job.made[2].corners);
        }
        job.source = {};
        const std::lock_guard lock(s.mutex);
        s.finished.push_back(std::move(job));
    }
}

bool in_memory(std::uint32_t at, std::uint32_t bytes) { return at >= 0x100000u && at < kRamSize && bytes <= kRamSize - at; }

void hand_over(const Entry &e, Job &job) {
    for (std::uint32_t k = 0; k < e.parts; ++k) {
        const std::uint32_t quads = ld32(e.list + k * 16 + 4), from = ld32(e.list + k * 16 + 8);
        if (!quads) continue;
        if (!in_memory(from, quads * 16)) return;
        auto &part = job.source.parts.emplace_back(quads * 4);
        std::memcpy(part.data(), g_ram + from, quads * 16);
    }
    Workshop &s = shop();
    const std::lock_guard lock(s.mutex);
    if (!s.started) s.started = true, std::thread(work).detach();
    s.wanted.push_back(std::move(job));
    s.wake.notify_one();
}

// Asks for the copies of a model, with the pose of somebody who has it
void order(const Entry &e, std::uint32_t record) {
    Job job;
    job.generation = g_generation, job.model = e.model;
    const std::uint32_t packet = ld32(record + (ld8(record + 0x2C) ? 8 : 12));
    if (!in_memory(packet, 0x2000)) return;
    // the matrices as they go to the vector unit: an UNPACK for up to 64 of them, then another one
    std::uint32_t bones = ld16(record + 0x1E), at = packet;
    if (!bones || bones > 120) return;
    while (bones) {
        const std::uint32_t now = std::min(bones, 64u);
        for (std::uint32_t i = 0; i < now; ++i) std::memcpy(job.source.pose.emplace_back().data(), g_ram + at + 16 + i * 64, 64);
        at += 16 + now * 64, bones -= now;
    }
    hand_over(e, job);
}

std::array<std::uint32_t, 8> looks_of(std::uint32_t at) {
    std::array<std::uint32_t, 8> w{};
    std::memcpy(w.data(), g_ram + at + 0x44, sizeof w);  // the first corner of the first batch
    return w;
}

bool same(const Entry &e) {
    return ld32(e.model + 0xC) == e.list && ld8(e.model + 0x70) == e.parts && ld32(e.list + 4) == e.quads && ld32(e.list + 8) == e.address && looks_of(e.address) == e.looks;
}

// Puts finished copies where the game can find them
void take(Job &job) {
    for (Entry &e : g_entries) {
        if (e.model != job.model || e.ready) continue;
        e.ready = true;
        for (std::size_t k = 0; k < job.made.size() && k < e.copies.size(); ++k) {
            const auto bytes = static_cast<std::uint32_t>(job.made[k].words.size() * 4);
            if (!bytes || g_next + bytes + 0x90 > g_end) return;
            const std::uint32_t model = g_next, list = model + 0x80, data = model + 0x90;
            std::memset(g_ram + model, 0, 0x90);
            st32(model + 0xC, list), st8(model + 0x70, 1);
            st32(list, 1), st32(list + 4, bytes / 16), st32(list + 8, data);
            std::memcpy(g_ram + data, job.made[k].words.data(), bytes);
            g_next = data + bytes;
            e.copies[k] = model;
        }
        return;
    }
}

int soft() {
    static const int v = [] { const char *e = std::getenv("DW4_SOFT"); return e ? std::atoi(e) : 1; }();
    return v;
}

// The body `first` as it is and over it `second`, `alpha` of 128: one model for this picture, 0 when that cannot be
std::uint32_t both(const Cpu &c, std::uint32_t record, std::uint32_t first, std::uint32_t second, std::uint32_t alpha) {
    const std::uint32_t place = c.r[21].w[0], bones = c.r[22].w[0], half = ld32(kRoom) & 1u;
    const std::uint32_t block = ld32(place + (ld32(kParity) & 1u) * 4), number = ld16(record + 0x1E), quads = number * 4 + (number > 64 ? 2 : 1);
    if (!in_memory(block, kConstants * 16) || !number || number > 120 || !in_memory(bones, quads * 16)) return 0;
    if (g_list_frame != frame_count() || !g_list) {
        g_list_frame = frame_count();
        g_list = kRoom + (half + 1) * kHalf - kLists * kListRoom + static_cast<std::uint32_t>(g_list_frame % kLists) * kListRoom, g_list_end = g_list + kListRoom;
    }
    const std::uint32_t one = ld8(first + 0x70), two = ld8(second + 0x70), parts = one + two + 6;
    const std::uint32_t model = g_list, list = model + 0x80, constants = list + parts * 16, start = constants + kConstants * 16;
    if (!one || !two || one > 32 || two > 32 || start + 16 > g_list_end) return ++g_soft_left_out, 0;
    std::memset(g_ram + model, 0, 0x80);
    st32(model + 0xC, list), st8(model + 0x70, static_cast<std::uint8_t>(parts));
    std::memcpy(g_ram + list, g_ram + ld32(first + 0xC), one * 16);
    const auto part = [&](std::uint32_t n, std::uint32_t size, std::uint32_t at) { st32(list + n * 16, 1), st32(list + n * 16 + 4, size), st32(list + n * 16 + 8, at), st32(list + n * 16 + 12, 0); };
    part(one, kConstants, constants), part(one + 1, quads, bones), part(one + 2, 1, start);
    std::memcpy(g_ram + list + (one + 3) * 16, g_ram + ld32(second + 0xC), two * 16);
    part(one + two + 3, kConstants, block), part(one + two + 4, quads, bones), part(one + two + 5, 1, start);  // and all as it was: his weapon is drawn with it too
    std::memcpy(g_ram + constants, g_ram + block, kConstants * 16);
    st32(constants + 0x40, 0x5000D), st32(constants + 0x44, 0);  // the alpha test of somebody who is transparent (0x1DE828)
    st32(constants + 0xEC, alpha);
    st32(start, 0x14000000), st32(start + 4, 0), st32(start + 8, 0), st32(start + 12, 0);  // MSCAL 0, as the game puts it behind the bones
    g_list = start + 16;
    return ++g_soft, model;
}

}  // namespace

// A battle begins or a state was loaded: other models may lie at the same places
void forget() {
    g_entries.clear();
    g_last.fill({});
    ++g_generation;
    const std::uint32_t half = (ld32(kRoom) ^ 1u) & 1u;
    st32(kRoom, half);
    g_next = kRoom + 16 + half * kHalf, g_end = kRoom + (half + 1) * kHalf - kLists * kListRoom, g_list = 0;
}

// Once per frame
void every_frame() {
    if (g_entries.empty()) return;
    std::deque<Job> finished;
    {
        Workshop &s = shop();
        const std::lock_guard lock(s.mutex);
        finished.swap(s.finished);
    }
    for (Job &job : finished)
        if (job.generation == g_generation) take(job);
    for (Entry &e : g_entries)
        if (e.model && !same(e)) e.model = 0, e.ready = false;  // its copies stay unused until the next battle
}

// The people of a view are about to be drawn
void view_begins(std::uint32_t view) {
    g_ahead.fill(0);
    if (view > 2) return;
    float m[4][4];
    std::memcpy(m, g_ram + here().view_matrix + view * 0x40, sizeof m);
    const float length = std::sqrt(m[0][3] * m[0][3] + m[1][3] * m[1][3] + m[2][3] * m[2][3]);
    if (!(length > 1e-6f) || !std::isfinite(length + m[3][3])) return;
    for (int i = 0; i < 4; ++i) g_ahead[i] = m[i][3] / length;
}

// The parts of the model (s1) of somebody (place s5) are about to be put into the drawing list
std::uint32_t model_drawn(Cpu &c) {
    const Settings &s = settings();
    g_level = 0;
    // FPS UNLOCK finds everybody again by this: his packet, sent just before, sets the TEST register, whose upper half the chip does not look at
    if (ps2::between::on()) {
        const std::uint32_t at = c.r[21].w[0], packet = ld32(at + (ld32(0x70003FF0) & 1u) * 4);
        if (in_memory(packet, 0xF0) && ld8(packet + 0x48) == 0x47) st32(packet + 0x44, ps2::between::person((at / 0x3A0 & 0x3FFu) | (ld16(at + 0x398) & 0x3FFFu) << 10 | (ld8(at + 0x39C) & 7u) << 24));
    }
    if (static const bool say = std::getenv("DW4_BODY_LOG") != nullptr; say) {  // horses and elephants: how solid they are drawn
        const std::uint32_t at = c.r[21].w[0], man = ld32(here().characters) + ld16(at + 0x398) * here().character_size, kind = ld32(man + 0x19C), packet = ld32(at + (ld32(0x70003FF0) & 1u) * 4);
        if (kind == 0x132 || kind == 0x133) std::fprintf(stderr, "[body] %llu: place %X, %u, kind %X, solid %02X (in the list %08X), +39C %02X, +394 %u, motion %u\n", static_cast<unsigned long long>(frame_count()), at, ld16(at + 0x398), kind, ld8(at + 0x39E), ld32(packet + 0xEC), ld8(at + 0x39C), ld16(at + 0x394), ld16(man + 0x40));
    }
    if (!mode() || (s.troops <= 24 && s.troop_view <= 1)) return 0;
    const std::uint32_t place = c.r[21].w[0], model = c.r[17].w[0];
    if (ld8(place + 0x39C) != 0) return 0;
    const std::uint32_t owner = ld16(place + 0x398);
    if (owner < 2) return 0;
    int level = 0;
    Last &last = g_last[(place / 0x3A0) % g_last.size()];
    const bool known = last.place == place && last.owner == owner && last.frame + 2 >= frame_count();  // he was in the picture before this one too
    if (mode() > 0) {
        level = std::min(mode(), 3);
    } else {
        if (last.place != place || last.owner != owner) last = {place, owner};
        if (g_ahead[0] != 0 || g_ahead[1] != 0 || g_ahead[2] != 0) {
            const std::uint32_t man = ld32(here().characters) + owner * here().character_size;
            float at[3];
            std::memcpy(at, g_ram + man, sizeof at);
            const float away = at[0] * g_ahead[0] + at[1] * g_ahead[1] + at[2] * g_ahead[2] + g_ahead[3];
            for (int k = 0; k < 3 && s.detail < 5; ++k)
                if (away > kFrom[k] * static_cast<float>(s.detail) * (last.level > k ? 0.93f : 1.0f)) level = k + 1;  // who has the thinner one keeps it a bit longer
        } else if (last.frame + 2 < frame_count()) last.level = 0;
        else level = last.level;  // the pause screen: as he was. Only somebody who has been there without a gap: whoever left the battle with Select + Start for the editor found his officer
                                  // in the body of a soldier who had stood far away (2026-12-25)
        last.frame = frame_count();
    }
    if (!known || ld8(place + 0x39E) < 0x80) last.step = 0;  // (who is transparent already changes at once)
    if (last.step) level = last.level;                       // first this change
    if (!level && !last.level && !last.step) return ++g_used[0], 0;
    if (!g_end) forget();
    Entry *found = nullptr;
    for (Entry &e : g_entries)
        if (e.model == model) found = &e;
    if (!found) {
        Entry e;
        e.model = model, e.list = ld32(model + 0xC), e.parts = ld8(model + 0x70);
        if (!e.parts || e.parts > 32 || !in_memory(e.list, e.parts * 16)) return 0;
        e.quads = ld32(e.list + 4), e.address = ld32(e.list + 8);
        if (!in_memory(e.address, 0x80)) return 0;
        const std::uint32_t man = ld32(here().characters) + owner * here().character_size, record = drawing_records() + ld8_wide(man + 0x196) * kDrawingSize;
        if (!ld8(record + 0x2C) && !ld8(record + 0x2D)) return 0;
        e.looks = looks_of(e.address);
        g_entries.push_back(e);
        order(e, record);
        return last.level = 0, ++g_used[0], 0;
    }
    if (!same(*found)) return last.level = last.step = 0, found->model = 0, found->ready = false, ++g_used[0], 0;  // another one has come to the same place since the last look (every_frame only looks in battles)
    const auto body = [&](int k) { return k ? found->copies[static_cast<std::size_t>(k - 1)] : model; };
    if (!body(level)) level = 0;
    if (level != last.level && !last.step) {
        if (known && soft() == 1 && !mode_forced() && body(last.level) && std::max(g_soft_now, g_soft_before) < kMostSoft) last.from = last.level, last.step = 1;
        last.level = level;
    }
    ++g_used[static_cast<std::size_t>(level)], g_level = level;
    std::uint32_t drawn = body(level);
    if (g_soft_frame != frame_count()) g_soft_before = g_soft_frame + 1 == frame_count() ? g_soft_now : 0, g_soft_now = 0, g_soft_frame = frame_count();
    if (last.step) {
        ++g_soft_now;
        const std::uint32_t man = ld32(here().characters) + owner * here().character_size, record = drawing_records() + ld8_wide(man + 0x196) * kDrawingSize;
        const int way = last.step * 2 * 128 / (kSoft + 1);  // 0 to 256
        const std::uint32_t old = body(last.from), two = old ? way < 128 ? both(c, record, old, drawn, static_cast<std::uint32_t>(way)) : both(c, record, drawn, old, static_cast<std::uint32_t>(std::max(256 - way, 1))) : 0;
        if (two) drawn = two;
        if (++last.step > kSoft) last.step = 0;
    }
    else if (soft() == 2 && level) {
        const std::uint32_t man = ld32(here().characters) + owner * here().character_size, record = drawing_records() + ld8_wide(man + 0x196) * kDrawingSize;
        if (const std::uint32_t two = both(c, record, drawn, drawn, 64)) drawn = two;
    }
    if (drawn != model) c.r[17].sd[0] = static_cast<std::int32_t>(drawn);
    return 0;
}

// The weapon of somebody whose simpler body was just drawn: simpler as well, when ANIMATION DETAIL is lower than usual. A weapon's record is made like a model's; its first 8 bytes say
// which picture it has
std::uint32_t simpler_weapon(std::uint32_t weapon) {
    if (!in_memory(weapon, 0x80) || weapon >= 0x2000000u) return weapon;  // those in our own memory have rules of their own
    Entry *found = nullptr;
    for (Entry &e : g_entries)
        if (e.model == weapon) found = &e;
    if (!found) {
        Entry e;
        e.model = weapon, e.list = ld32(weapon + 0xC), e.parts = ld8(weapon + 0x70);
        if (!e.parts || e.parts > 32 || !in_memory(e.list, e.parts * 16)) return weapon;
        e.quads = ld32(e.list + 4), e.address = ld32(e.list + 8);
        if (!in_memory(e.address, 0x80)) return weapon;
        e.looks = looks_of(e.address);
        g_entries.push_back(e);
        Job job;
        job.generation = g_generation, job.model = weapon, job.source.rigid = true;
        job.source.pose.push_back({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
        hand_over(e, job);
        return weapon;
    }
    if (!same(*found)) return found->model = 0, found->ready = false, weapon;
    const std::uint32_t copy = found->copies[static_cast<std::size_t>(g_level - 1)];
    if (!copy) return weapon;
    st32(copy, ld32(weapon)), st32(copy + 4, ld32(weapon + 4));
    return ++g_weapons, copy;
}

void weapon_drawn(Cpu &c) {
    if (const int a = settings().animation; !g_level || a < 1 || a > 3) return;
    for (const std::size_t r : {17u, 16u})
        if (c.r[r].w[0]) c.r[r].sd[0] = static_cast<std::int32_t>(simpler_weapon(c.r[r].w[0]));
}

void report() {
    std::uint32_t ready = 0;
    for (const Entry &e : g_entries) ready += e.copies[2] != 0;
    std::fprintf(stderr, "[thin] drawn in full %u, half %u, quarter %u, seventh %u; %u models, %zu asked for, %u KB\n", g_used[0], g_used[1], g_used[2], g_used[3], ready, g_entries.size(),
                 g_end ? (g_next - (g_end - kHalf)) / 1024 : 0);
    std::fprintf(stderr, "[thin] two bodies %u times, %u without room; simpler weapons %u\n", g_soft, g_soft_left_out, g_weapons);
    g_weapons = g_soft = g_soft_left_out = 0;
    g_used.fill(0);
    for (const Entry &e : g_entries)
        if (!e.copies[2]) std::fprintf(stderr, "[thin] without copies: model %X, %u parts at %X, first %u quadwords at %X, %s\n", e.model, e.parts, e.list, e.quads, e.address, e.ready ? "came back" : "not back");
}

}  // namespace dw4ce::far_models
