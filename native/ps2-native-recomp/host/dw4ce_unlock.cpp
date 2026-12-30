// LOCKED CHARACTERS: characters are earned as in Dynasty Warriors 4 (the owner, 2026-12-30). Xtreme Legends still has all of the original's rules, word for word (0x14A0F0 when a story of Musou
// Mode is finished, 0x14A290 after each of its stages, 0x14A600 for certain battles, and the page of the results that shows who is new); only its beginning is another one: everybody is there.
// So with this on the two questions "is this character there" (0x13D090) and "is this force open" (0x13D3A0) are answered from notes of our own, which begin as in DW4 and are filled by those rules.
//
// The notes stand in the save itself, in the bytes that say whether a force is open (0x464678, every second one): the game only asks whether they are 0. Bit 0 is what the game wrote,
// bit 1 the force, bits 2 to 7 six characters each. So they are kept, taken back and left with the save, and whoever turns this off has everybody again.
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"
#include "ps2/memory.hpp"

#include <cstdio>

namespace dw4ce::unlock {

using namespace ps2;

namespace {

constexpr std::uint32_t kForces = 0x464678, kForceCount = 8, kPeople = 42, kReturn = 1;
constexpr std::uint32_t kStory = 0x46EEA0;  // what happened in the story that is played; some rules ask for it
constexpr std::uint32_t kNoise = 0x0C066A00;  // jal 0x19A800, by which the overlay is known
// DW4's own beginning (SLUS_206.53, 0x3071C0 and 0x307758)
constexpr std::uint8_t kFirstPeople[] = {1, 2, 3, 11, 13, 14, 15, 21, 31}, kFirstForces[] = {0, 1, 2};

template <class R> void set(R &r, std::uint32_t value) { r.sd[0] = static_cast<std::int32_t>(value); }
std::uint32_t place(std::uint32_t who) { return kForces + who / 6 * 2; }
std::uint32_t bit(std::uint32_t who) { return 4u << who % 6; }
void add(std::uint32_t at, std::uint32_t bits) { st8(at, static_cast<std::uint8_t>(ld8(at) | bits)); }
bool begun() {
    for (std::uint32_t f = 0; f < kForceCount; ++f)
        if (ld8(kForces + f * 2) & ~1u) return true;
    return false;
}
int there() {
    int n = 0;
    for (std::uint32_t i = 0; i < kPeople; ++i) n += (ld8(place(i)) & bit(i)) != 0;
    return n;
}
void begin(ps2::Cpu &c) {
    if (begun()) return;
    for (const std::uint8_t f : kFirstForces) add(kForces + f * 2, 2);
    for (const std::uint8_t who : kFirstPeople) add(place(who), bit(who));
    // A save from before: stories that were finished count, by the same rules. What hung on single battles in them is not known any more
    const std::uint32_t story = ld32(kStory);
    st32(kStory, 0);
    Guest g(c);
    int stories = 0;
    for (std::uint32_t f = 0; f < kForceCount; ++f) {
        if (!ld8(kForces + f * 2 + 1)) continue;
        ++stories, add(kForces + f * 2, 2);
        for (std::uint32_t stage = 0; stage < 10; ++stage) g.arg(0, f), g.arg(1, stage), g.call(0x14A290);
        g.arg(0, f), g.call(0x14A0F0);
    }
    st32(kStory, story);
    std::fprintf(stderr, "[unlock] this save begins with %d of %u characters, %d stories were finished before\n", there(), kPeople, stories);
}

}  // namespace

bool locked(std::uint32_t who) { return settings().locked && who < kPeople && begun() && !(ld8(place(who)) & bit(who)); }

std::uint32_t is_there(ps2::Cpu &c) {  // 0x13D090
    const std::uint32_t who = c.r[4].w[0];
    if (!settings().locked || who >= kPeople) return 0;
    begin(c);
    set(c.r[2], (ld8(place(who)) & bit(who)) != 0);
    return c.r[31].w[0] | kReturn;
}
std::uint32_t is_open(ps2::Cpu &c) {  // 0x13D3A0
    const std::uint32_t force = c.r[4].w[0];
    if (!settings().locked || force >= kForceCount) return 0;
    begin(c);
    set(c.r[2], (ld8(kForces + force * 2) & 2) != 0);
    return c.r[31].w[0] | kReturn;
}
// The rules open somebody. Once a save has these notes they go on while the setting is off, too
std::uint32_t opens(ps2::Cpu &c) {  // 0x13D060
    const std::uint32_t who = c.r[4].w[0];
    if (who >= kPeople || !c.r[5].w[0] || (!settings().locked && !begun())) return 0;
    begin(c);
    if (!(ld8(place(who)) & bit(who))) {
        add(place(who), bit(who));
        std::fprintf(stderr, "[unlock] character %u is there now, %d of %u\n", who, there(), kPeople);
    }
    return 0;
}
std::uint32_t opens_force(ps2::Cpu &c) {  // 0x13D370
    const std::uint32_t force = c.r[4].w[0];
    if (force >= kForceCount || !c.r[5].w[0] || (!settings().locked && !begun())) return 0;
    begin(c);
    if (!(ld8(kForces + force * 2) & 2)) std::fprintf(stderr, "[unlock] force %u is open now\n", force);
    add(kForces + force * 2, 3);
    return c.r[31].w[0] | kReturn;
}

// ---------------------------------------------------------------- Legend Mode, the page with everybody's picture (an overlay)

// 0x61AEA0: the page begins, its pictures are unpacked. Whoever is locked has his in grey: the colours of the picture itself
std::uint32_t legend_opens(ps2::Cpu &c) {
    if (ld32(0x61AEA0) != 0x27BDFF80u || ld32(0x61B194) != kNoise || !settings().locked) return 0;
    begin(c);
    const std::uint32_t page = ld32(0x3630F4);
    int grey = 0;
    for (std::uint32_t who = 0; who < kPeople; ++who) {
        if (!locked(who)) continue;
        const std::uint32_t picture = page + 0x8400 + (who + 0xD) * 0x140, file = ld32(picture + 0x118) & 0x1FFFFFF, colours = ld32(picture + 0x130) & 0x1FFFFFF, count = ld16(file + 0x1E);
        if (!colours || count > 256 || (ld8(file + 0x22) & 0x3F) != 3) continue;  // 32 bits a colour
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t v = ld32(colours + i * 4), light = ((v & 0xFF) * 77 + (v >> 8 & 0xFF) * 150 + (v >> 16 & 0xFF) * 29) >> 8;
            st32(colours + i * 4, (v & 0xFF000000u) | light * 0x10101u);
        }
        ++grey;
    }
    std::fprintf(stderr, "[unlock] legend mode: %d of %u pictures in grey, %d are locked\n", grey, kPeople, static_cast<int>(kPeople) - there());
    return 0;
}
// 0x61B18C: v0 is whether Cross was pressed, with a picture to choose
std::uint32_t legend_chosen(ps2::Cpu &c) {
    if (ld32(0x61B188) != 0x30424000u || ld32(0x61B194) != kNoise || !c.r[2].w[0] || !settings().locked) return 0;
    const std::uint32_t sp = c.r[29].w[0], who = ld32(c.r[18].w[0] + ld32(sp + 0x7C) * 0xA8 + ld32(sp + 0x78) * 4 + 0xFD6C);
    if (!locked(who)) return 0;
    Guest g(c);
    g.arg(0, 7), g.call(0x19A800);  // the sound for "that cannot be"
    set(c.r[2], 0);
    return 0;
}

}  // namespace dw4ce::unlock
