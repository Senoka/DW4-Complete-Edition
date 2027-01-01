// Dynasty Warriors 4 Complete Edition: the addresses of SLUS_208.12, Xtreme Legends (dw4ce_addresses.hpp).

#include "dw4ce_addresses.hpp"

namespace dw4ce {

#define ENTER(address) address##u

const Addresses kXlAddresses{
    .characters = 0x3623C0, .character_size = 0x230, .member_size = 0x40, .squads = 0x490CF0, .free_members = 0x49F920, .players = 0x362D78, .flags = 0x3626F0, .cells = 0x49DCA0,
    .models = 0x7619DC0, .models_at = 0,
    .view_matrix = 0x45B6E0, .views = 0x45A8A0, .matrices = 0x45AF60, .ahead_x = 0x45B268, .ahead_z = 0x45B288, .view_far = 0x490C1C, .packet = 0x44DD80, .lights = 0x55B4B0,
    .stage_light = 0x362AF4, .place_kind = 0x5D5AA0, .place_rules = 0x31BF08, .place_fire = 0,
    .simple_from = 0x362928, .clear_objects = 0x4EA7A0, .clear_objects_count = 0x362968, .draw_clear_objects = 0x18A070,
    .goal_of = 0x207650, .ground_at = 0x136160, .put_at = 0x1EB670, .wall_between = 0x1711E0, .stick = 0x217140, .sight = 0x1356D0, .view_turned = 0x139800, .stop_feet = 0x1EC040, .look_at_target = 0x205A40,
    .squad_goes = ENTER(0x16A8E8), .squad_stays = ENTER(0x16A908), .squad_asked = ENTER(0x160E5C), .squad_asked_again = ENTER(0x160F04), .placed_member = 18,
    .looks_back = {0x16F720, 0x16F8C0, 0x16F420, 0x16F308, 0x16F558}, .wants_back = {0x16F6FC, 0x16F89C, 0x16F3FC, 0x16F2E4, 0x205A88}, .target_found = ENTER(0x2DCB48),
    .player_asked = {{0x2057B0, 0x205930}, {0x2059A0, 0x205A40}}, .circle_done = ENTER(0x206038), .strikes = {0x2037F0, 0x203C60},
    .soldier_fights = ENTER(0x16F7C0), .other_fights = ENTER(0x16F960), .line_fights = ENTER(0x16F428), .state_go_in = 0xF, .squad_kinds = 0x3626B0, .squad_plans = 0x3626A0,
    .morale = 0x46C5DC, .morale_side = 4160, .morale_commander = 416, .other_member = 16,
    .next_body = ENTER(0x1DA6E0), .next_pair = ENTER(0x1DA6D0), .body_kind = 18,
    .sound_back = {0x1979B8, 0x1979B8}, .sound_play = {0, 0}, .sound_queue = 0x4ECC60, .sound_queued = 0x362A38, .sound_ready = 0x362898, .crowd_noise = 0x362F6C,
    .pose_half = ENTER(0x1D78D4), .pose_done = ENTER(0x1D7938), .pose_record = 18, .pose_owner = 17, .pose_man = 16,
    .pose_routine = 0x1D7650, .pose_back = 0x1D7408, .pose_last = 0, .pose_more = 0x7C74, .pose_skipped = 20,
    .person_left_out = ENTER(0x1DDA48), .listed_place = 20,
    .effects = 0x55C160, .hit_before = ENTER(0x1E2CB0), .hit_first = ENTER(0x1E28A8), .hit_noted = 0x1E2CB0,
    .horses = 0x3623E0, .last_horse = 0x55A9E4, .horse_made = 0x1D26A0, .horse_gone = 0x1D2390, .horse_cries = 0x19A650, .motion_begins = 0x1C4F90, .pads = 0x5801D8,
    .parry_wanted = ENTER(0x1CA1B8),
    .stage = 0x362300, .names = 0x3345B0, .ground_head = 0x362910, .ground_points = 0x36290C, .things = 0x362900, .things_wide = 0x4E6FB8,
};

}  // namespace dw4ce
