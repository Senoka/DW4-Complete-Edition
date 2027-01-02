// SKIP SILENT SCENES: a scene of the story with one of the 19 characters of Samurai Warriors in it, in which he says nothing that is heard, is skipped as with START.
//
// Both games look at START in one routine, once a step of a scene (0x20BAF0, Empires 0x208D20), and what follows is theirs: it waits until the picture is there, lets it fade, and goes through
// the rest of the script at once, so whatever the scene decides happens. Here only the button is pressed for the player, before that routine looks at it. Nothing else reads the buttons during a
// scene: a question, SELECT PROPOSAL and the pages behind a scene come when it is over, and the button is gone then.
//
// Never: what belongs to a duel (bit 7 of a scene's flags: the challenge, which both may accept, and its end), films and the staff roll (no scenes of this kind), scenes without one of the 19.
//
// Empires: outside of battles there are 32 scenes, each with a list of up to 15 who are in it. The 19 have their words there as text alone, so each of these scenes with one of them is a silent one.
// Xtreme Legends: only a player can be one of them. The scene's script says whether he comes into the picture and whether he speaks. Where he does he has the voice of the created man or woman. The
// last 42 battles are the Legends, one for each character in the order of their records: there the player stands in the hero's place and has the hero's voice, but for one who says nothing.

#include "dw4ce.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_silent.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>

namespace dw4ce::silent {

using namespace ps2;

namespace {

constexpr std::uint32_t kStart = 8, kOfDuel = 0x80;

bool wanted() { return settings().skip_silent && dw5::on(); }
void press(std::uint32_t pressed) { st32(pressed, ld32(pressed) | kStart); }

bool silent_xl(const Cpu &c) {
    constexpr std::uint32_t kSteps = 0x578448, kSquad = 0x5783B1, kBattle = 0x46ECF6, kRecordOf = 0x1431A0;
    constexpr std::uint32_t kComes = 41, kSpeaks = 14, kSkipped = 0x5C, kEnd = 0xFFFF, kStep = 32, kMostSteps = 2000;  // numbers of steps
    constexpr std::uint32_t kLegends = 89, kZhenJi = 30;
    if (const std::uint32_t battle = ld8(kBattle); battle >= kLegends && battle != kLegends + kZhenJi) return false;
    Guest g(c);
    g.arg(0, 0), g.arg(1, ld8(kSquad));
    if (!dw5::samurai(g.call(kRecordOf))) return false;
    bool comes = false;
    for (std::uint32_t at = ld32(kSteps), i = 0; i < kMostSteps && ld16(at) != kEnd; ++i, at += kStep) {
        if (ld16(at) == kSpeaks) return false;
        comes |= ld16(at) == kComes;
        if (ld16(at) == kSkipped) at += ld16(at + 2) * kStep;
    }
    return comes;
}

bool silent_empires() {
    constexpr std::uint32_t kInScene = 0x69F170, kMostInScene = 15, kRecords = 0x400, kCampaigns = 0x2000000;
    if (!(ld32(0x3C8130) & kCampaigns)) return false;
    for (std::uint32_t i = 0; i < kMostInScene; ++i)
        if (const std::uint32_t record = ld32(kInScene + i * 4); record < kRecords && dw5::samurai(record)) return true;
    return false;
}

// The first step of a scene sets it up: START counts from the second one on
std::uint32_t look(std::uint32_t flags, std::uint32_t step, std::uint32_t pressed, bool (*silent)(const Cpu &), const Cpu &c) {
    static bool is = false;
    if (!step) return is = false, 0;
    if (step == 1 && (is = wanted() && !(ld32(flags) & kOfDuel) && silent(c))) std::fprintf(stderr, "[scene] %llu: one of Samurai Warriors is in it and has no voice: skipped\n", static_cast<unsigned long long>(frame_count()));
    if (is) press(pressed);
    return 0;
}

}  // namespace

std::uint32_t scene_xl(Cpu &c) { return look(0x578434, ld16(0x57844C), 0x362D18, silent_xl, c); }
std::uint32_t scene_empires(Cpu &c) { return look(0x5FE000, ld32(0x5FE01C), 0x3C86E0, [](const Cpu &) { return silent_empires(); }, c); }

}  // namespace dw4ce::silent
