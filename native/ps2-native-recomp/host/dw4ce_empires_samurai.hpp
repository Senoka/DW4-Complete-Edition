#pragma once
// The characters of Samurai Warriors as officers of Empires (dw4ce_empires_samurai.cpp)

#include "ps2/generated.hpp"

#include <cstddef>
#include <cstdint>

namespace dw4ce::samurai {

void tables(std::uint32_t styles, std::uint32_t bodies);  // how far the tables of moves and bodies have moved; 0: they are not here
std::uint32_t look_of(ps2::Cpu &, std::uint32_t player);  // the costume a player has in the battle that is set up
std::uint32_t weapon_level(ps2::Cpu &, std::uint32_t which);  // of this one of the 19, 0 to 10

// hooks
std::uint32_t battle_begins(ps2::Cpu &), file_wanted(ps2::Cpu &), weapon_class(ps2::Cpu &), name_asked(ps2::Cpu &), bar_wanted(ps2::Cpu &), bar_loaded(ps2::Cpu &), talker_loaded(ps2::Cpu &),
    voice_asked(ps2::Cpu &), face_asked(ps2::Cpu &), says_leading(ps2::Cpu &), says_ready(ps2::Cpu &), says_first(ps2::Cpu &), says_second(ps2::Cpu &),
    says_third(ps2::Cpu &), cries_head(ps2::Cpu &), says_on_map(ps2::Cpu &), heard_on_map(ps2::Cpu &), scene_speaks_next(ps2::Cpu &), scene_player_next(ps2::Cpu &), scene_speaks(ps2::Cpu &), scene_text(ps2::Cpu &), says_test(ps2::Cpu &),
    duel_asked(ps2::Cpu &), duel_said(ps2::Cpu &),
    versus_may(ps2::Cpu &), versus_may_too(ps2::Cpu &), versus_before(ps2::Cpu &), versus_after(ps2::Cpu &), versus_lit(ps2::Cpu &), versus_dim(ps2::Cpu &), versus_same_kind(ps2::Cpu &),
    costume_swings(ps2::Cpu &), costume_kept(ps2::Cpu &), costume_asked(ps2::Cpu &), costume_offered(ps2::Cpu &), costume_before(ps2::Cpu &), costume_next(ps2::Cpu &), costume_marks(ps2::Cpu &),
    figures_many(ps2::Cpu &), figures_records(ps2::Cpu &), figures_look(ps2::Cpu &), figures_swing(ps2::Cpu &), figures_swing_too(ps2::Cpu &), recorded(ps2::Cpu &), painting_edited(ps2::Cpu &), talker_edited(ps2::Cpu &), scene_file(ps2::Cpu &),
    versus_begins(ps2::Cpu &), versus_frames(ps2::Cpu &), versus_next(ps2::Cpu &), versus_place(ps2::Cpu &), versus_mark(ps2::Cpu &), versus_moves(ps2::Cpu &), versus_painting(ps2::Cpu &), versus_figure(ps2::Cpu &), versus_other_kind(ps2::Cpu &), versus_buttons(ps2::Cpu &), versus_name(ps2::Cpu &), versus_counted(ps2::Cpu &), versus_count(ps2::Cpu &),
    scene_over(ps2::Cpu &), scene_armed(ps2::Cpu &), ruler_there(ps2::Cpu &);
std::uint32_t campaign_made(ps2::Cpu &), behind_far(ps2::Cpu &), behind_near(ps2::Cpu &), campaign_kept(ps2::Cpu &), campaign_again(ps2::Cpu &), officers_listed(ps2::Cpu &), new_ruler(ps2::Cpu &), dismissed(ps2::Cpu &),
    thrown_about(ps2::Cpu &), campaign_written(ps2::Cpu &), campaign_read(ps2::Cpu &), save_chosen(ps2::Cpu &), card_ready(ps2::Cpu &), card_taken(ps2::Cpu &);
std::uint32_t officer_offered(ps2::Cpu &);
bool officer(std::uint32_t number);  // one of theirs
// The game has just asked whether the number in the register `is` is an officer's, below 280, and has the answer in `answer`: theirs are behind that
template <std::size_t is, std::size_t answer> std::uint32_t officer_too(ps2::Cpu &c) {
    if (officer(c.r[is].w[0])) c.r[answer].sd[0] = 1;
    return 0;
}

void talker_picture(std::uint32_t k, std::uint32_t at);  // the painting of one of the 19 (0 to 18) who speaks on the map, 192 x 256, to this place
}  // namespace dw4ce::samurai
