// Dynasty Warriors 4 Complete Edition: the addresses of SLUS_209.38, Empires (dw4ce_addresses.hpp).

#include "dw4ce_addresses.hpp"

namespace dw4ce::empires {

#define ENTER(address) address##u

const Addresses kAddresses{
    .characters = 0x3C7E48, .character_size = 0x240, .member_size = 0x4C, .squads = 0x508FF0, .free_members = 0x518190, .players = 0x3C8708, .flags = 0x3C8130, .cells = 0x516510,
    .models = 0, .models_at = 0x3C84C8,
    .view_matrix = 0x4C0970, .views = 0x4BFB30, .matrices = 0x4C01F0, .ahead_x = 0x4C04F8, .ahead_z = 0x4C0518, .view_far = 0x508F1C, .packet = 0x4B3800, .lights = 0x5E3540,
    .stage_light = 0x3C84D8, .place_kind = 0x65FF90, .place_rules = 0, .place_fire = 5,
    .simple_from = 0x3C8354, .clear_objects = 0x565B00, .clear_objects_count = 0x3C8394, .draw_clear_objects = 0x184E20,
    .goal_of = 0x204650, .ground_at = 0x1363E0, .put_at = 0x1E9180, .wall_between = 0x16E6C0, .stick = 0x214E70, .sight = 0x1359A0, .view_turned = 0x139CF0, .stop_feet = 0x1E9BE0, .look_at_target = 0x202040,
    .squad_goes = ENTER(0x1683F8), .squad_stays = ENTER(0x16841C), .squad_asked = ENTER(0x15F39C), .squad_asked_again = ENTER(0x15F448), .placed_member = 17,
    .looks_back = {0x16D3D0, 0x16D4E8, 0x16D0CC, 0x16CF18, 0x16D208}, .wants_back = {0x16D3B0, 0x16D4C8, 0x16D0AC, 0x16CEF8, 0x20208C}, .target_found = ENTER(0x2D6E28),
    .player_asked = {{0x201DC0, 0x201F40}, {0x201FB0, 0x202040}}, .circle_done = ENTER(0x202610), .strikes = {0x1FFEC0, 0x2003A0},
    .soldier_fights = ENTER(0x16D404), .other_fights = ENTER(0x16D51C), .line_fights = ENTER(0x16D0D4), .state_go_in = 0xE, .squad_kinds = 0x3C8110, .squad_plans = 0x3C8100,
    .morale = 0x4D7B94, .morale_side = 420, .morale_commander = 42, .other_member = 17,
    .next_body = ENTER(0x1D8820), .next_pair = ENTER(0x1D8810), .body_kind = 16,
    .sound_back = {0x191858, 0x1918D0}, .sound_play = {0x1947A0, 0x194850}, .sound_queue = 0, .sound_queued = 0x3C8424, .sound_ready = 0, .crowd_noise = 0x3C894C,
    .pose_half = ENTER(0x1D5A50), .pose_done = ENTER(0x1D5AB0), .pose_record = 19, .pose_owner = 18, .pose_man = 17,
    .pose_routine = 0x1D5740, .pose_back = 0x1D54F4, .pose_last = 0x31, .pose_more = 0x7C00, .pose_skipped = 21,
    .person_left_out = ENTER(0x1DBCC4), .listed_place = 19,
    .effects = 0x5E3DD0, .hit_before = ENTER(0x1E0930), .hit_first = ENTER(0x1E0598), .hit_noted = 0x1E0930,
    .horses = 0x3C7E68, .last_horse = 0x5E2A74, .horse_made = 0x1D0670, .horse_gone = 0x1D0380, .horse_cries = 0x1956A0, .motion_begins = 0x1C2730, .pads = 0x6069D8,
    .parry_wanted = ENTER(0x1C8C8C),
    .stage = 0, .names = 0x397A10, .ground_head = 0x3C833C, .ground_points = 0x3C8338, .things = 0x3C832C, .things_wide = 0x562318,
};

}  // namespace dw4ce::empires
