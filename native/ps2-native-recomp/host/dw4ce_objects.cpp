// Dynasty Warriors 4 Complete Edition: houses, fences and trees far away (see dw4ce.cpp for how hooks work).
//
// The game has a second, simpler model for some of the objects of its land, a tenth to a third of them, and changes from one to the other at once: to the
// simpler one 3,500 units ahead of the camera, back at 3,000 (with two players 2,000 and 1,500). SCENERY DETAIL moves that place away and makes the change
// a soft one: for a fifth of a second both models are drawn, first the new one appearing over the old one, then the old one fading over the new one.
//
// For the second one the game's own way with half transparent objects is used. It has a list of up to 32 of them. What goes in there are entries as all objects have them (16 bytes: +0 the object, +4 its textures, +8 flags, 0x10000: the simpler model, +12 the picture it
// was last drawn in). Ours have a flag of their own, 0x1000000, and beside it how solid they are; the game takes that from the object itself (+0x8C), so
// the number is put in where it has read it.
//
// Tests: DW4_OBJECTS=0 switches the soft change off. DW4_OBJECTS=2: every object that has a simpler model is drawn once more with the model it has, half
// transparent, which must not be seen. DW4_OBJECTS_FROM=<frame>:<distance>: from that frame on the change is there, so that it can be watched while the
// camera rests. DW4_OBJECTS_LOG=1 says how many there were.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace dw4ce::objects {

using namespace ps2;

namespace {

constexpr std::uint32_t kSimple = 0x10000, kOurs = 0x1000000, kSolidAt = 17;  // flags of an entry; bits 17 to 23: how solid ours is, 0 to 127
constexpr std::uint32_t kMost = 32;                 // places in the game's list
constexpr float kFrom = 3000, kFromTwo = 1500, kNever = 1e9f;
constexpr int kSoft = 12;                           // pictures a change takes, as with the soldiers
constexpr std::uint32_t kKeptWhileDrawn = 0x1C000;  // flags of an object: the game keeps a list of these, once each

struct Seen {
    std::uint64_t frame = 0;
    bool simple = false, from = false;
    int step = 0;
};
std::unordered_map<std::uint32_t, Seen> g_seen;  // by entry and by player: the two look at it from different places
struct Second {
    std::uint32_t object, textures;
    bool simple;
    std::uint32_t solid;
};
std::vector<Second> g_second;
std::uint64_t g_second_frame = 0;
std::uint32_t g_changes = 0, g_drawn = 0, g_left_out = 0;

int mode() {
    static const int m = [] { const char *v = std::getenv("DW4_OBJECTS"); return v ? std::atoi(v) : 1; }();
    return m;
}

// The game has decided which model an object of a view gets: `kind` its two models, `flags` what will be added to those of its entry
void decided(std::uint32_t entry, std::uint32_t kind, std::uint32_t &flags, bool second_player) {
    if (!ld32(kind + 4)) return;
    const int soft = mode();
    if (!soft || (settings().objects < 1 && soft < 2)) return;
    const std::uint32_t object = ld32(entry), old = ld32(entry + 8);
    if (ld32(object + 0x88) & kKeptWhileDrawn) return;
    const bool wanted = (flags | old) & kSimple;
    if (g_second_frame != frame_count()) g_second.clear(), g_second_frame = frame_count();
    if (soft == 2) {
        g_second.push_back({object, ld32(entry + 4), wanted, 64});
        return;
    }
    Seen &seen = g_seen[entry | (second_player ? 1u : 0u)];
    const std::uint64_t now = frame_count();
    if (seen.frame == now) return;
    if (seen.frame + 2 < now) seen.step = 0, seen.simple = wanted;  // it was not in the picture before this one
    else if (!seen.step && wanted != seen.simple) seen.from = seen.simple, seen.simple = wanted, seen.step = 1, ++g_changes;
    seen.frame = now;
    if (!seen.step) return;
    const int way = seen.step * 2 * 128 / (kSoft + 1);  // 0 to 256
    const bool first = way < 128, whole = first ? seen.from : seen.simple;
    g_second.push_back({object, ld32(entry + 4), !whole, static_cast<std::uint32_t>(std::clamp(first ? way : 256 - way, 1, 127))});
    if (++seen.step > kSoft) seen.step = 0;
    flags &= ~kSimple;
    st32(entry + 8, (old & ~kSimple) | (whole ? kSimple : 0u));
}

}  // namespace

// A battle begins or a state was loaded: other objects may lie at the same places
void forget() { g_seen.clear(), g_second.clear(); }

// Once per frame: from where on the game takes the simpler models. It writes the number itself when it has loaded a battle
void every_frame() {
    const std::uint32_t at = here().simple_from;
    const float now = std::bit_cast<float>(ld32(at)), usual = two_players() ? kFromTwo : kFrom;
    if (!(now > 0)) return;  // no battle yet
    const int wanted = settings().objects;
    const float from = wanted >= 5 ? kNever : usual * static_cast<float>(std::max(wanted, 1));
    static const char *test = std::getenv("DW4_OBJECTS_FROM");
    unsigned long long when = 0;
    float there = 0;
    if (test && std::sscanf(test, "%llu:%f", &when, &there) == 2 && frame_count() >= when) st32(at, std::bit_cast<std::uint32_t>(std::max(there, 1.0f)));
    else if (from != now && (wanted > 1 || (now != kFrom && now != kFromTwo))) st32(at, std::bit_cast<std::uint32_t>(from));
    static const bool log = std::getenv("DW4_OBJECTS_LOG") != nullptr;
    if (log && frame_count() % 60 == 0) {
        std::fprintf(stderr, "[objects] frame %llu: from %.0f, %u changes began, %u second models drawn, %u without room, %zu known\n", static_cast<unsigned long long>(frame_count()), from, g_changes,
                     g_drawn, g_left_out, g_seen.size());
        g_changes = g_drawn = g_left_out = 0;
    }
}

std::uint32_t decided_xl(Cpu &c) { return decided(c.r[16].w[0], c.r[23].w[0], c.r[3].w[0], c.r[22].w[0] != 0), 0; }
std::uint32_t decided_empires(Cpu &c) { return decided(c.r[17].w[0], c.r[16].w[0], c.r[5].w[0], ld32(c.r[29].w[0] + 0xE8) != 0), 0; }

// The land of a view is drawn, its people are about to be: here the second models are, by the game's own routine for half transparent objects. It calls that
// at the very end of a view, for objects between the camera and the player; smoke in front of a house far away would vanish behind ours then.
void draw_second(const Cpu &c, std::uint32_t view) {
    if (g_second.empty()) return;
    if (g_second_frame == frame_count()) {
        const std::uint32_t list = here().clear_objects, count = here().clear_objects_count;  // behind the number: the end of the same for the pieces of the land
        std::uint32_t before[kMost], ours = 0;
        // Our entries lie on the game's stack, below what the call may be given: what is above the console's 32 MB is full of models in a large battle
        Guest g(c);
        const std::uint32_t room = g.scratch - 0x40 - kMost * 16;
        g.w.r[29].sd[0] = static_cast<std::int32_t>(room - 0x40);
        std::memcpy(before, g_ram + list, sizeof before);
        const std::uint32_t counted = ld32(count), pieces = ld32(count + 4);
        for (const Second &s : g_second) {
            if (ours == kMost) {
                ++g_left_out;
                continue;
            }
            const std::uint32_t entry = room + ours * 16;
            st32(entry, s.object), st32(entry + 4, s.textures), st32(entry + 8, kOurs | s.solid << kSolidAt | (s.simple ? kSimple : 0u)), st32(entry + 12, 0);
            st32(list + ours++ * 4, entry), ++g_drawn;
        }
        st32(count, ours), st32(count + 4, 0);
        g.arg(0, view), g.call(here().draw_clear_objects);
        std::memcpy(g_ram + list, before, sizeof before);
        st32(count, counted), st32(count + 4, pieces);
    }
    g_second.clear();
}

// An object is drawn: s1 the flags of its entry, f20 how solid it is, 0 to 1
std::uint32_t how_solid(Cpu &c) {
    const std::uint32_t flags = c.r[17].w[0];
    if (flags & kOurs) c.f[20] = std::bit_cast<std::uint32_t>(static_cast<float>(flags >> kSolidAt & 0x7F) / 128);
    return 0;
}

}  // namespace dw4ce::objects
