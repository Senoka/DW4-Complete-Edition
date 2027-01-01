// Dynasty Warriors 4 Complete Edition: our own code inside Empires' program (SLUS_209.38).
//
// Empires was compiled anew by its makers, so none of the addresses of dw4ce.cpp fit here; what is found in both programs has the same name in
// both files. native/port.sh takes the HOOK and ENTER lines of this file for port.sh emp, as it takes those of the other files for Xtreme Legends.

#include "dw4ce_painted.hpp"
#include "dw4ce_empires.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_clash.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <cstdio>
#include <iterator>

namespace dw4ce::empires {

using namespace ps2;

namespace {

#define ENTER(address) address##u

// ---------------------------------------------------------------- one of three games
//
// In the Complete Edition Empires is a mode of the main menu (dw4ce_mainmenu.cpp). It starts in its own menu, SELECT MODE, without the logos
// and the opening, and from there the triangle button leads back.
constexpr std::uint32_t kShown = 0x3C809C;       // the logos have been shown
constexpr std::uint32_t kPressed = 0x3C86E0, kTriangle = 0x1000;
constexpr std::uint32_t kHint = 0x5A4EC0;        // the line at the bottom that says what the buttons do: 0 none
constexpr std::uint32_t kSetHint = 0x1AE710, kMoveHint = 0x1AE6A0, kDrawHint = 0x1AE4C0, kEndHint = 0x1AE490;
constexpr std::uint32_t kSelectEnterBack = 25;   // number of the line
constexpr std::uint32_t kPlaySound = 0x195850, kSoundBack = 3;
constexpr std::uint32_t kLeave = 0x13;           // a mode the main loop does not know

// 0x12E128: the first mode, the logos. s0: whether they were cut short, which leads straight to the menu.
std::uint32_t logos(Cpu &c) {
    if (!complete_edition() || ld32(kShown)) return 0;
    c.r[16].sd[0] = 1;
    return ENTER(0x12E180);
}

// 0x1F265C, every frame of the menu before the buttons are looked at. s1: the mode it returns.
std::uint32_t menu_buttons(Cpu &c) {
    unique::now();
    if (edited::opens_editor(c)) return ENTER(0x1F27B4);
    if (!complete_edition() || !(ld32(kPressed) & kTriangle)) return 0;
    Guest g(c);
    g.arg(0, kSoundBack), g.call(kPlaySound);
    c.r[17].sd[0] = kLeave;
    return ENTER(0x1F27B4);  // it fades out
}

// 0x1F2BF0: the menu is drawn, except for the windows over it and the fade
std::uint32_t menu_drawn(Cpu &c) {
    if (!complete_edition()) return 0;
    if (!ld32(kHint)) {
        Guest g(c);
        g.arg(0, kSelectEnterBack), g.arg(1, 0xFFFE), g.arg(2, 1), g.call(kSetHint);
    }
    Guest(c).call(kMoveHint);
    Guest(c).call(kDrawHint);
    return 0;
}

// 0x1F28EC: the menu is left
std::uint32_t menu_ends(Cpu &c) {
    if (complete_edition()) Guest(c).call(kEndHint);
    return 0;
}

// 0x12E2C0 in the main loop: a mode it does not know. It goes to the menu again, which waits until EMPIRE MODE is chosen the next time.
std::uint32_t unknown_mode(Cpu &c) {
    if (complete_edition() && c.r[19].w[0] == kLeave) start_xl();
    return 0;
}

#define HOOK(address, function) {address, function}
constexpr Hook kHooks[] = {
    HOOK(0x12E128, logos),
    HOOK(0x12EA60, clash::list_closes),
    HOOK(0x1DF440, clash::camera_moves),
    HOOK(0x1AD680, camera::scene_lines),
    HOOK(0x21AA40, pause::asked_empires),
    HOOK(0x2194B4, pause::page_empires),
    HOOK(0x1ABAB0, pause::drawn_empires),
    HOOK(0x1F265C, menu_buttons),
    HOOK(0x1F2BF0, menu_drawn),
    HOOK(0x1F28EC, menu_ends),
    HOOK(0x12E2C0, unknown_mode),
    HOOK(0x12E104, edited::mode_begins),
    HOOK(0x13AFF0, edited::taken_empires),
    HOOK(0x13B140, edited::taken_empires),
    HOOK(0x13B2B0, edited::taken_empires),
    HOOK(0x13B400, edited::taken_empires),
    HOOK(0x13B128, edited::taken_back),
    HOOK(0x13B490, edited::written_empires),
    HOOK(0x1FD3E4, edited::voice_unpacked),
    HOOK(0x6A8A20, edited::empires_files),
    HOOK(0x143F10, edited::voice_named),
    // larger tables
    HOOK(0x16E7F0, tables_made),
    HOOK(0x1CA3A0, unique::battle),
    HOOK(0x1C9570, looks::parts_loaded),
    HOOK(0x1C8FD0, looks::parts_placed),
    HOOK(0x1C7FF0, looks::parts_freed),
    HOOK(0x20BEA0, looks::parts_drawn),
    HOOK(0x14F170, looks::face_sent_of),
    HOOK(0x14F220, looks::face_asked),
    HOOK(0x14F270, looks::face_sent),
    HOOK(0x14F2F0, looks::bar_wanted),
    HOOK(0x2DE6E0, looks::scene),
    HOOK(0x13E350, unique::weapon_asked),
    HOOK(0x1C65F0, unique::weapon_held),
    HOOK(0x1437E0, unique::weapon_equipped),
    HOOK(0x1C6F48, unique::plain_weapons),
    HOOK(0x1513C4, looks::talker_loaded),
    HOOK(0x1513D8, looks::talker_loaded),
    HOOK(0x20BD80, looks::talker_edited),
    HOOK(0x20BB10, looks::painting_edited),
    HOOK(0x13E7A0, looks::body_asked_empires),
    HOOK(0x14F380, looks::bar_loaded),
    HOOK(0x12E830, memory_wanted),
    HOOK(0x12E700, memory_freed),
    HOOK(0x12E650, reserve::made),
    HOOK(0x12E8BC, reserve::given),
    HOOK(0x12E8D0, reserve::wanted_anywhere),
    HOOK(0x12E92C, reserve::given),
    HOOK(0x1304A4, reserve::file_queued),
    HOOK(0x1308E0, reserve::files_linked),
    HOOK(0x169424, member_made),
    HOOK(0x1B8074, pair_read),
    HOOK(0x1B8210, pair_noted),
    HOOK(0x1B8180, pairs_cleared_s3),  // the branches before the instructions that clear the word in the record
    HOOK(0x1B8198, pairs_cleared_s3),
    HOOK(0x1B81A0, pairs_cleared_s3),
    HOOK(0x1B8288, pairs_cleared_s3),
    HOOK(0x1CD974, pairs_cleared_s4),
    // how far one sees
    HOOK(0x156580, far_asked),
    HOOK(0x1565A0, fog_begins),
    HOOK(0x12CCDC, fog_ends),
    HOOK(0x195BEC, fixes::sign_seen),
    HOOK(0x195AF8, bars::asked_empires),
    HOOK(0x195BB4, bars::point_empires),
    HOOK(0x195E90, bars::bar_empires),
    HOOK(0x196060, bars::name_empires),
    HOOK(0x188B98, level_matrices),
    HOOK(0x188350, land::row_empires),
    HOOK(0x187FA0, land::box_drawn_empires),
    HOOK(0x187EC0, land::box_seen_empires),
    HOOK(0x139724, camera_about),
    HOOK(0x13972C, camera_matrices),
    HOOK(0x13A2E0, camera::angle_wanted),
    HOOK(0x1ED64C, camera::follows),
    HOOK(0x1EE76C, camera::follows),
    HOOK(0x1EE204, camera::follows_attack),
    HOOK(0x1884A0, cells_begin),
    HOOK(0x1885A4, cells_row),
    HOOK(0x1885D4, cells_row),
    HOOK(0x1885F8, cells_row),
    HOOK(0x12EA00, buffers_made),
    // squads
    HOOK(0x216520, squad_radius),  // where they stay: one player, two players
    HOOK(0x216558, squad_radius),
    HOOK(0x216590, squad_radius),
    HOOK(0x2165D4, squad_radius),
    HOOK(0x21660C, squad_radius),
    HOOK(0x216680, squad_radius),  // where they are made
    HOOK(0x2166B8, squad_radius),
    HOOK(0x2166F0, squad_radius),
    HOOK(0x216734, squad_radius),
    HOOK(0x21676C, squad_radius),
    HOOK(0x1403F8, squad_people),
    HOOK(0x1686AC, squad_made),
    // the same as in Xtreme Legends
    HOOK(0x1DDEE8, player_input),
    HOOK(0x1CE6B0, whistle::horse_moves),
    HOOK(0x1C81D8, fixes::styles_joined),
    HOOK(0x1C8C70, fixes::parry_loaded),
    HOOK(0x1DA190, fixes::musou_begun),
    HOOK(0x1BDFC0, fixes::gauge_moves),
    HOOK(0x1849B0, painted::new_ground),
    HOOK(0x1BAFD8, fixes::bolt_thrown),
    HOOK(0x1BAFFC, fixes::bolt_made),
    HOOK(0x1B9DE0, fixes::somebody_finished),
    HOOK(0x1E080C, fixes::thing_hits),
    HOOK(0x1B96C0, fixes::blow_meets),
    HOOK(0x168380, squads::kept),
    HOOK(0x15F394, squads::wanted),
    HOOK(0x15F440, squads::wanted_again),
    HOOK(0x168B80, squads::placed),
    HOOK(0x168C9C, squads::made),
    HOOK(0x1917C0, crowd::sound_at),
    HOOK(0x1947A0, crowd::sound),
    HOOK(0x194850, crowd::sound),
    HOOK(0x194B20, crowd::sounds_sent),
    HOOK(0x2508D0, crowd::noise),
    HOOK(0x1D7F60, crowd::push_all),
    HOOK(0x1D8140, crowd::push_one),
    HOOK(0x1D82B4, crowd::push_pair),
    HOOK(0x202040, crowd::target_kept),
    HOOK(0x2D6E04, crowd::target_new),
    HOOK(0x216320, crowd::player_near),
    HOOK(0x1E0564, crowd::was_hit),
    HOOK(0x1E0878, crowd::is_hit),
    HOOK(0x1E2C04, crowd::none_hit),
    HOOK(0x16D370, crowd::contact_soldier),
    HOOK(0x16D47C, crowd::contact_other),
    HOOK(0x16D06C, crowd::contact_line),
    HOOK(0x16DAF0, crowd::morale_changes),
    HOOK(0x2024EC, crowd::circle_starts),
    HOOK(0x202650, crowd::circle_goes_on),
    HOOK(0x202700, crowd::circle_goes_on),
    HOOK(0x2003A0, crowd::strike),
    HOOK(0x1DD804, near_people::program_started),
    HOOK(0x1D54E8, far_people::new_turn),
    HOOK(0x1D5778, far_people::pose_wanted),
    HOOK(0x1D5AA4, far_people::pose_next),
    HOOK(0x1DBB90, hidden::people_begin),
    HOOK(0x1DBCB8, hidden::person_listed),
    HOOK(0x21B2B0, hidden::sun_asked),
    HOOK(0x21BA6C, hidden::sun_laid),
    HOOK(0x1DCB58, far_models::model_drawn),
    HOOK(0x187628, objects::decided_empires),
    HOOK(0x185668, objects::how_solid),
    // the GRAPHICS page
    HOOK(0x6A51F0, option_pictures),
    HOOK(0x6A53BC, option_pictures_sent),
    HOOK(0x6A8160, option_list),
    HOOK(0x6A77B8, option_frame),
    HOOK(0x6A5930, option_sprite),
    HOOK(0x6A5638, option_letters),
    HOOK(0x1832FC, bars::morale_empires),
};

}  // namespace

const Hook *hooks(std::size_t &count) {
    count = std::size(kHooks);
    return kHooks;
}

void starts() { limits_forget(), sheet_forget(); }

void every_frame() {
    if (complete_edition()) set_ee_speed(ee_percent(settings().power));
    limits_every_frame();
    sheet_every_frame();
}

}  // namespace dw4ce::empires

namespace dw4ce::pause {
const std::uint32_t kEmpiresPage = ENTER(0x2194B4), kEmpiresPicture = ENTER(0x2190E0);
}
