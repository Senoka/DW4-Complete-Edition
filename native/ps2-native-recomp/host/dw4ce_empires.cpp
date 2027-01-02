// Dynasty Warriors 4 Complete Edition: our own code inside Empires' program (SLUS_209.38).
//
// Empires was compiled anew by its makers, so none of the addresses of dw4ce.cpp fit here; what is found in both programs has the same name in
// both files. native/port.sh takes the HOOK and ENTER lines of this file for port.sh emp, as it takes those of the other files for Xtreme Legends.

#include "dw4ce_swguards.hpp"
#include "dw4ce_swlead.hpp"
#include "dw4ce_painted.hpp"
#include "dw4ce_empires.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_clash.hpp"
#include "dw4ce_command.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_force_where.hpp"
#include "dw4ce_gates.hpp"
#include "dw4ce_gear.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_empires_samurai.hpp"
#include "dw4ce_silent.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_swfx.hpp"
#include "dw4ce_swmoves.hpp"
#include "dw4ce_swslow.hpp"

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
    HOOK(0x1D7C0C, gates::steps),
    HOOK(0x1DF440, [](Cpu &c) { const std::uint32_t to = swmoves::follows(c); return to ? to : clash::camera_moves(c); }),
    HOOK(0x1AD680, camera::scene_lines),
    HOOK(0x21AA40, force::empires::asked),  // these three also bring the settings in the pause (dw4ce_pause.cpp)
    HOOK(0x2194B4, force::empires::page),
    HOOK(0x1ABAB0, [](Cpu &c) { command::drawn(c); return force::empires::drawn(c); }),
    HOOK(0x2237B8, command::page_empires),
    HOOK(0x22B3F8, command::title_empires),
    HOOK(0x180590, [](Cpu &c) { command::stage_orders(c); return 0u; }),
    HOOK(0x1659E0, [](Cpu &c) { command::saved(c); return 0u; }),
    HOOK(0x1F265C, menu_buttons),
    HOOK(0x1F2BF0, menu_drawn),
    HOOK(0x1F28EC, menu_ends),
    HOOK(0x12E2C0, unknown_mode),
    HOOK(0x12E104, edited::mode_begins),
    HOOK(0x13AFF0, edited::taken_empires),
    HOOK(0x13B140, samurai::card_taken),
    HOOK(0x13B2B0, samurai::card_taken),
    HOOK(0x13B400, edited::taken_empires),
    HOOK(0x13B128, edited::taken_back),
    HOOK(0x13B490, edited::written_empires),
    HOOK(0x1FD3E4, edited::voice_unpacked),
    HOOK(0x1FD4E8, edited::unpacked_in_empires),
    HOOK(0x6A8A20, edited::empires_files),
    HOOK(0x6A6A00, empires_editor::moves_set),
    HOOK(0x6ABA50, empires_editor::place_asked),
    HOOK(0x143FD0, empires_editor::name_asked),
    HOOK(0x2370A0, empires_editor::figure_shown),
    HOOK(0x237400, empires_editor::figure_moves),
    HOOK(0x143F10, edited::voice_named),
    // larger tables
    HOOK(0x16E7F0, tables_made),
    HOOK(0x1CA3A0, samurai::battle_begins),
    HOOK(0x1C9570, looks::parts_loaded),
    HOOK(0x1C8FD0, looks::parts_placed),
    HOOK(0x1C7FF0, looks::parts_freed),
    HOOK(0x20BEA0, looks::parts_drawn),
    HOOK(0x14F170, looks::face_sent_of),
    HOOK(0x14F220, samurai::face_asked),
    HOOK(0x14F270, looks::face_sent),
    HOOK(0x14F2F0, samurai::bar_wanted),
    HOOK(0x2DE6E0, looks::scene),
    HOOK(0x13E350, unique::weapon_asked),
    HOOK(0x1C65F0, unique::weapon_held),
    HOOK(0x1437E0, unique::weapon_equipped),
    HOOK(0x1C6F48, unique::plain_weapons),
    HOOK(0x1513C4, samurai::talker_loaded),
    HOOK(0x1513D8, samurai::talker_loaded),
    HOOK(0x20BD80, samurai::talker_edited),
    HOOK(0x20BB10, samurai::painting_edited),
    HOOK(0x13E7A0, looks::body_asked_empires),
    HOOK(0x14F380, samurai::bar_loaded),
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
    HOOK(0x26DE30, camera::ending_view),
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
    HOOK(0x1BDFC0, [](Cpu &c) { swmoves::each_frame(c); return fixes::gauge_moves(c); }),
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
    // the characters of Samurai Warriors: who they are and what belongs to them (dw4ce_dw5.cpp, dw4ce_empires_samurai.cpp)
    HOOK(0x13D060, [](Cpu &c) { const std::uint32_t to = dw5::records_in_empires(c); const std::uint32_t was = ld32(0x3C80F4); swguards::records(); if (ld32(0x3C80F4) != was) c.r[2].sd[0] = static_cast<std::int32_t>(ld32(0x3C80F4)); return to; }),  // (the routine goes on with v0, and writes into the records of its officers)
    HOOK(0x130460, samurai::file_wanted),
    HOOK(0x130C80, samurai::file_wanted),
    HOOK(0x13CEB0, samurai::weapon_class),
    HOOK(0x1C6934, dw5::items_read),
    HOOK(0x1C6B40, dw5::weapons_wanted),
    HOOK(0x1C6AE0, dw5::weapons_came),
    HOOK(0x1C6A40, dw5::weapons_go),
    HOOK(0x1CD6C0, [](Cpu &c) { swguards::weapon_given(c); return dw5::weapon_given(c); }),
    HOOK(0x1DC3F0, [](Cpu &c) { const std::uint32_t to = swguards::weapon_of_whom(c); return to ? to : dw5::weapon_of_whom(c); }),
    HOOK(0x1F072C, [](Cpu &c) { swlead::reach_asked(c); return swguards::reach_asked(c); }),
    HOOK(0x1E1438, swguards::bolt_drawn),
    HOOK(0x1DC488, [](Cpu &c) { const std::uint32_t to = dw5::weapon_drawn(c); far_models::weapon_drawn(c); return to; }),
    HOOK(0x1DC948, dw5::weapon_was_drawn),
    HOOK(0x144070, dw5::weapon_named),
    HOOK(0x131010, dw5::weapon_picture),
    HOOK(0x223250, dw5::duel_stance),
    HOOK(0x2232E0, dw5::duel_stance),
    HOOK(0x2055CC, dw5::duel_camera),
    HOOK(0x20562C, dw5::duel_camera),
    // The motions of a duel's scene are in 29 packs, and a battle loads those that the weapons of the players and of the enemy's commanders ask for (0x2D7D90): a table for the game's own 47 kinds
    HOOK(0x2D7DD4, dw5::duel_camera),
    HOOK(0x2D7E98, dw5::duel_camera),
    HOOK(0x209E00, dw5::duel_camera),  // and the scene itself asks for the player's kind and the other one's (when which sound comes, the camera)
    HOOK(0x209FC4, dw5::duel_camera),
    HOOK(0x20ADB4, dw5::scene_hands),
    HOOK(0x1956A0, dw5::swing),
    HOOK(0x144160, dw5::name_asked),
    HOOK(0x144100, samurai::name_asked),
    HOOK(0x139210, dw5::names_painted),
    HOOK(0x138C60, [](Cpu &c) { return dw5::name_drawn(c, 0x138C60); }),
    HOOK(0x138DE0, [](Cpu &c) { return dw5::name_drawn(c, 0x138DE0); }),
    HOOK(0x138F50, [](Cpu &c) { return dw5::name_drawn(c, 0x138F50); }),
    HOOK(0x1390D0, [](Cpu &c) { return dw5::name_drawn(c, 0x1390D0); }),
    HOOK(0x1389B0, [](Cpu &c) { return dw5::name_drawn(c, 0x1389B0, 1); }),
    HOOK(0x1D5B40, dw5::fingers_rest),
    HOOK(0x1BB010, dw5::element),
    HOOK(0x1D5C30, dw5::common_motion),
    HOOK(0x1E03F4, dw5::thrown_read),
    HOOK(0x1E1558, dw5::thrown_drawn),
    HOOK(0x1A14A0, dw5::charge_flash),
    HOOK(0x25AAD0, dw5::called_out),
    HOOK(0x1D4320, dw5::ribbon_drawn),
    HOOK(0x1B84D0, [](Cpu &c) { const std::uint32_t to = swslow::throws(c); return to ? to : dw5::thrown_from(c); }),
    HOOK(0x1DB100, [](Cpu &c) { const std::uint32_t to = swslow::steps(c); return to ? to : dw5::charge_drawn(c); }),
    HOOK(0x1527F0, swfx::moves),
    HOOK(0x12CD34, swfx::drawn),
    HOOK(0x2EA760, samurai::campaign_made),
    HOOK(0x2EA840, samurai::behind_far),
    HOOK(0x2EA850, samurai::behind_near),
    HOOK(0x2EA680, samurai::campaign_kept),
    HOOK(0x2EA66C, samurai::campaign_again),
    HOOK(0x2EAD50, samurai::officers_listed),
    HOOK(0x2ECDDC, samurai::new_ruler),
    HOOK(0x2FCE24, samurai::ruler_there),
    HOOK(0x13E7D0, samurai::voice_asked),
    HOOK(0x6A8240, samurai::versus_begins),
    HOOK(0x6A68F0, samurai::versus_frames),
    HOOK(0x6A61A4, samurai::versus_next),
    HOOK(0x6A60A8, samurai::versus_place),
    HOOK(0x6A62AC, samurai::versus_mark),
    HOOK(0x6A9AF0, samurai::versus_moves),
    HOOK(0x6A6D30, samurai::versus_painting),
    HOOK(0x6A9520, samurai::versus_figure),
    HOOK(0x6A9864, samurai::versus_other_kind),
    HOOK(0x6A9250, samurai::versus_may), HOOK(0x6A92C4, samurai::versus_may), HOOK(0x6A93E0, samurai::versus_may), HOOK(0x6A5738, samurai::versus_may_too),
    HOOK(0x6A9274, samurai::versus_before), HOOK(0x6A92E8, samurai::versus_after), HOOK(0x6A93EC, samurai::versus_same_kind), HOOK(0x6A5728, samurai::versus_lit), HOOK(0x6A5764, samurai::versus_dim),
    HOOK(0x1C9158, samurai::costume_swings), HOOK(0x2EB718, samurai::costume_kept), HOOK(0x2EB794, samurai::costume_asked), HOOK(0x300EB0, samurai::costume_offered), HOOK(0x300270, samurai::costume_offered),
    HOOK(0x21F9BC, samurai::figures_many), HOOK(0x21FAAC, samurai::figures_records), HOOK(0x21FB4C, samurai::figures_look), HOOK(0x21E1C4, samurai::figures_swing), HOOK(0x21DDB0, samurai::figures_swing_too),
    HOOK(0x35C8F8, samurai::costume_before), HOOK(0x35C928, samurai::costume_next), HOOK(0x35CC9C, samurai::costume_marks),
    HOOK(0x1AE7B0, samurai::versus_buttons),
    HOOK(0x2234F4, samurai::versus_name),
    HOOK(0x21FD90, samurai::versus_counted),
    HOOK(0x21FE10, samurai::versus_count),
    HOOK(0x1AA4F0, samurai::says_leading),
    HOOK(0x1AA590, samurai::says_ready),
    HOOK(0x1AA830, samurai::says_first),
    HOOK(0x1AA700, samurai::says_second),
    HOOK(0x1AA5D0, samurai::says_third),
    HOOK(0x16EFA0, samurai::cries_head),
    HOOK(0x16EE10, samurai::recorded),
    HOOK(0x344270, samurai::says_on_map),
    HOOK(0x326FD0, samurai::heard_on_map),
    HOOK(0x2050C0, samurai::scene_speaks_next),
    HOOK(0x205170, samurai::scene_player_next),
    HOOK(0x207CBC, samurai::scene_speaks),
    HOOK(0x24EFE0, samurai::scene_text),
    HOOK(0x1785F0, samurai::says_test),
    HOOK(0x207DDC, samurai::scene_speaks),
    HOOK(0x2231D0, samurai::duel_asked),
    HOOK(0x2D8450, samurai::duel_said),
    HOOK(0x2DEEA0, samurai::scene_file),
    HOOK(0x2DEBF0, samurai::scene_over),
    HOOK(0x1C7610, samurai::scene_armed),
    HOOK(0x208D20, silent::scene_empires),
    HOOK(0x2EAC1C, samurai::dismissed),
    HOOK(0x2ECF08, samurai::thrown_about),
    HOOK(0x2E9E10, samurai::campaign_written),
    HOOK(0x2EA028, samurai::campaign_read),
    HOOK(0x13BEB0, samurai::save_chosen),
    HOOK(0x13B5AC, samurai::card_ready),
    HOOK(0x13B678, samurai::card_ready),
    HOOK(0x206694, (samurai::officer_too<19, 2>)),
    HOOK(0x34C284, samurai::officer_offered),
    HOOK(0x2DE258, (samurai::officer_too<4, 3>)),
    HOOK(0x2DE730, (samurai::officer_too<16, 1>)),
    HOOK(0x2E9F84, (samurai::officer_too<8, 1>)),
    HOOK(0x2EA0D4, (samurai::officer_too<4, 2>)),
    HOOK(0x2F84CC, (samurai::officer_too<4, 2>)),
    HOOK(0x2F871C, (samurai::officer_too<4, 2>)),
    HOOK(0x2F8748, (samurai::officer_too<16, 2>)),
    HOOK(0x2F876C, (samurai::officer_too<16, 1>)),
    HOOK(0x2F902C, (samurai::officer_too<20, 1>)),
    HOOK(0x2F908C, (samurai::officer_too<16, 1>)),
    HOOK(0x2F933C, (samurai::officer_too<19, 1>)),
    HOOK(0x2F939C, (samurai::officer_too<16, 1>)),
    HOOK(0x337EFC, (samurai::officer_too<21, 1>)),
    HOOK(0x3399AC, (samurai::officer_too<2, 1>)),
    HOOK(0x33E224, (samurai::officer_too<17, 2>)),
    HOOK(0x33E258, (samurai::officer_too<17, 2>)),
    HOOK(0x34717C, (samurai::officer_too<17, 1>)),
    HOOK(0x34726C, (samurai::officer_too<17, 1>)),
    HOOK(0x3473AC, (samurai::officer_too<19, 3>)),
    HOOK(0x3478B0, (samurai::officer_too<17, 3>)),
    HOOK(0x34B384, (samurai::officer_too<18, 2>)),
    HOOK(0x1FBB60, (samurai::officer_too<2, 1>)),
    HOOK(0x2D7E88, (samurai::officer_too<4, 1>)),
    // how they move, and everybody slow while one of them uses his Musou
    HOOK(0x1C1C70, swmoves::buttons),
    HOOK(0x1BF190, swmoves::stick),
    HOOK(0x1A1790, swmoves::flash),
    HOOK(0x1EC1A0, swmoves::still),
    HOOK(0x1BE640, swmoves::way),
    HOOK(0x1B8A14, [](Cpu &c) { return swmoves::reach(c, c.r[19].w[0]); }),
    HOOK(0x1B8D78, [](Cpu &c) { return swmoves::reach(c, c.r[17].w[0]); }),
    HOOK(0x1D4034, [](Cpu &c) { return swmoves::reach(c, c.r[19].w[0]); }),
    HOOK(0x1BA330, [](Cpu &c) { const std::uint32_t to = swmoves::struck(c); return to ? to : swslow::struck(c); }),
    HOOK(0x1C3FF0, swmoves::hurt),
    HOOK(0x1C3E50, swmoves::gains),
    HOOK(0x12CDE0, swslow::begins),
    HOOK(0x12D440, swslow::begins),
    HOOK(0x1BD800, swslow::goes_on),
    HOOK(0x1C2C60, swslow::sounds),
    HOOK(0x1DA2C0, swslow::steps),
    HOOK(0x1D6C10, swslow::walks),
    HOOK(0x1D7250, swslow::rides),
    HOOK(0x1D6020, swslow::before_ground),
    HOOK(0x1D54D0, swslow::after_ground),
    HOOK(0x1D5740, swslow::stands),
    HOOK(0x1E09A0, swslow::flies),
    HOOK(0x1C1190, swslow::shoots),
    HOOK(0x1B8C70, swslow::meets),
    // the GRAPHICS page
    HOOK(0x6A51F0, option_pictures),
    HOOK(0x6A53BC, option_pictures_sent),
    HOOK(0x6A8160, option_list),
    HOOK(0x6A77B8, option_frame),
    HOOK(0x6A5930, option_sprite),
    HOOK(0x6A5638, option_letters),
    HOOK(0x1832FC, bars::morale_empires),
    // the player's own squads
    HOOK(0x1450C0, [](Cpu &c) { command::begins(); return force::empires::set_up(c); }),
    HOOK(0x1452D0, force::empires::tables_there),
    HOOK(0x145300, force::empires::commanders_there),
    HOOK(0x1416A0, force::empires::groups_made),
    HOOK(0x257F84, force::empires::written),
    HOOK(0x140400, force::empires::soldier_of),
    HOOK(0x1404E0, force::empires::leader_of),
    HOOK(0x1456B0, force::empires::cleared),
    HOOK(0x218EBC, force::empires::briefing_made),
    HOOK(0x22B3EC, force::empires::title_drawn),
    HOOK(0x146844, force::empires::briefing_over),
    HOOK(0x15EDE0, [](Cpu &c) { command::every_picture(c); return force::empires::every_picture(c); }),
    HOOK(0x15DEE0, [](Cpu &c) { const std::uint32_t sent = command::may_enter(c); return sent ? sent : force::may_enter(c); }),
    HOOK(0x16D164, force::archers_walk),
    HOOK(0x201BE0, force::leader_goes),
    HOOK(0x156E90, force::right_up_to_it),
    HOOK(0x16C0A0, force::between_thoughts),
    HOOK(0x16C710, force::full_thought),
    HOOK(0x2D4700, force::abilities),
    HOOK(0x196038, force::empires::bar_coloured),
    HOOK(0x1C491C, force::empires::created),
    HOOK(0x1C5DE4, gear::worked_out),
    HOOK(0x1B9CD0, force::empires::struck),
    HOOK(0x15F9B8, force::empires::far_blow),
    HOOK(0x15F9DC, force::empires::far_beaten),
    HOOK(0x15FB04, force::empires::far_leader),
};

}  // namespace

const Hook *hooks(std::size_t &count) {
    count = std::size(kHooks);
    return kHooks;
}

void starts() { limits_forget(), sheet_forget(); }

void every_frame() {
    if (complete_edition()) set_ee_speed(ee_percent(film_plays() ? 1 : settings().power));
    limits_every_frame();
    sheet_every_frame();
    force::empires::words_every_frame();
    command::every_frame();
}

}  // namespace dw4ce::empires

namespace dw4ce::command {
const std::uint32_t kEmpiresLoop = ENTER(0x2237B4), kEmpiresPicture = ENTER(0x2190E0);
}
namespace dw4ce::pause {
const std::uint32_t kEmpiresPage = ENTER(0x2194B4), kEmpiresPicture = ENTER(0x2190E0);
}
