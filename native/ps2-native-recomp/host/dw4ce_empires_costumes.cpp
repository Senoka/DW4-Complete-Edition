// The two costumes of the 19 of Samurai Warriors in Empires, where the game lets its own characters choose: VS MODE (dw4ce_empires_versus.cpp) and, in a campaign, FORM ARMY, where the one who leads has a
// page with his figure.
//
// The game counts six looks: three bodies, each in two colours. Who has chosen which stands in VS MODE beside who the players are, in a campaign in the officer's own sixteen bytes (+0xC, bits 23 to 25,
// 0x2EB700 and 0x2EB780), and the battle asks there (0x1C8FF0, 0x1C9730). The row of a body of ours has its second costume as the looks 2 and 3, so all that loads a body is right as it is. What was
// missing: the pages let only the first 42 choose, and the hair and the clothes of the two costumes swing by rows of their own. Nobody else wears a second one: an officer of the computer has look 0.

#include "dw4ce_empires_samurai.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"

#include "ps2/memory.hpp"

namespace dw4ce::samurai {

using namespace ps2;

namespace {

constexpr std::uint32_t kRecords = 0x3C80F4, kRecordSize = 26, kFigures = 0x3C8734, kCampaign = 0x6A1920, kOfficer = 16, kLook = 0x17;
void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
std::uint32_t record_at(std::uint32_t record) { return ld32(kRecords) + record * kRecordSize; }
std::uint32_t body_of(std::uint32_t k) { return ld8(record_at(dw5::kEmpiresRecord + k) + 4); }
// Which of the 19 has this body
std::uint32_t with_body(std::uint32_t body) { return dw5::on() && dw5::swing_of(body, 0) ? body - body_of(0) : dw5::kOfSw1; }
// Whom the page with the figure shows
std::uint32_t shown() { return with_body(ld8(record_at(ld32(kFigures)) + 4)); }

}  // namespace

// ---------------------------------------------------------------- the battle
// 0x1C9158: v1, the row for how the clothes of a body (s0) swing, goes into its place; s5 is the look
std::uint32_t costume_swings(Cpu &c) {
    if (!dw5::on()) return 0;
    const std::uint32_t row = dw5::swing_of(c.r[16].w[0], c.r[21].w[0]);
    return row ? set(c.r[3], row), 0 : 0;
}

// ---------------------------------------------------------------- a campaign: the officer's own bytes
// 0x2EB718, 0x2EB794: v1 whether this officer (s1; s0) is one of those who have a look; a1 the look the page gives him, 0 or 1 for ours
std::uint32_t costume_kept(Cpu &c) {
    if (!officer(c.r[17].w[0])) return 0;
    return set(c.r[3], 1), set(c.r[5], (c.r[5].w[0] & 1) * 2), 0;
}
std::uint32_t costume_asked(Cpu &c) { return officer(c.r[16].w[0]) ? set(c.r[3], 1), 0 : 0; }

// ---------------------------------------------------------------- FORM ARMY and its page with the figure
// 0x300EB0, 0x300270: at whether who leads (his body is v0) may choose: for the line of buttons, and for the button
std::uint32_t costume_offered(Cpu &c) { return with_body(c.r[2].w[0]) < dw5::kOfSw1 ? set(c.r[1], 1), 0 : 0; }
// 0x21F9BC: v1 whether the body s4 has looks, a1 how many figures are loaded
std::uint32_t figures_many(Cpu &c) { return with_body(c.r[20].w[0]) < dw5::kOfSw1 ? set(c.r[3], 1), set(c.r[5], 2), 0 : 0; }
// 0x21FAAC: the six records for the figures have been filled, as if the number of the body (s4) were that of the moves too
std::uint32_t figures_records(Cpu &c) {
    const std::uint32_t k = with_body(c.r[20].w[0]);
    if (k >= dw5::kOfSw1) return 0;
    for (std::uint32_t i = 0; i < 6; ++i)
        for (const std::uint32_t at : {6u, 0x16u}) st8(record_at(ld32(kFigures) + i) + at, ld8(record_at(dw5::kEmpiresRecord + k) + at));
    return dw5::figure_of(c, k), 0;
}
// 0x21FB4C: a3 the look of the next figure (s0)
std::uint32_t figures_look(Cpu &c) { return with_body(c.r[20].w[0]) < dw5::kOfSw1 ? set(c.r[7], c.r[16].w[0] * 2), 0 : 0; }
// 0x21E1C4, 0x21DDB0: the row for how the clothes of the next figure (s2) swing, v1 and v0
std::uint32_t figures_swing(Cpu &c) { return shown() < dw5::kOfSw1 ? set(c.r[3], dw5::swing_of(body_of(shown()), c.r[18].w[0] * 2)), 0 : 0; }
std::uint32_t figures_swing_too(Cpu &c) { return shown() < dw5::kOfSw1 ? set(c.r[2], dw5::swing_of(body_of(shown()), c.r[18].w[0] * 2)), 0 : 0; }
// 0x35C8F8, 0x35C928: v1, which one is chosen, goes on by 5 or by 1, of six; s0 the page
std::uint32_t costume_before(Cpu &c) { return shown() < dw5::kOfSw1 ? set(c.r[3], 2 - (c.r[3].w[0] & 1)), 0 : 0; }
std::uint32_t costume_next(Cpu &c) { return shown() < dw5::kOfSw1 ? set(c.r[3], 6 - (c.r[3].w[0] & 1)), 0 : 0; }
// 0x35CC9C: the six marks for the looks are about to be drawn (s3): four of them are not there
std::uint32_t costume_marks(Cpu &c) {
    constexpr std::uint32_t kMark = 0x90;
    for (std::uint32_t i = 2; shown() < dw5::kOfSw1 && i < 6; ++i)
        for (const std::uint32_t colour : {0x68u, 0x78u}) st32(c.r[19].w[0] + i * kMark + colour, 0);
    return 0;
}

}  // namespace dw4ce::samurai
