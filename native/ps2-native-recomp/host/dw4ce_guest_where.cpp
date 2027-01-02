// Dynasty Warriors 4 Complete Edition: where Xtreme Legends has what the characters of Samurai Warriors need (dw4ce_guest_where.hpp).

#include "dw4ce_addresses.hpp"
#include "dw4ce_guest_where.hpp"
#include "dw4ce_swguards.hpp"

namespace dw4ce::guests {

#define ENTER(address) address##u

const Where kXl{
    .records = 0x362678, .record_size = 24, .record_weapon = 0x15, .first_player = 0,
    .items = 0x362AB8, .models = 0x54F2A0, .styles = swguards::kStyleRows, .bodies = kinds::kRows, .swing = 0x362AF8, .files = 0x453320, .thrown = 0x362B08, .things = 0x362400,
    .nothing = 0xAC9,
    .held = 0x3860,
    .duel = 8, .counter = 0x362618, .enough = 0x7E, .half_pictures = 2,
    .widths = 0x300600, .letters = 0x300980, .mix = 0x319640, .light = 0x319680, .name_room = 0x458A40, .name_picture = 0x458F40,
    .side_matrices = {0x45B860, 0x45B3E0, 0x45B560, 0x45AF60, 0x45B6E0, 0x45B0E0},
    .fog = 0x490C10,
    .file_queued = 0x130140, .freed = 0x12E4B0, .picture_sent = 0x133670, .picture_part = 0x132F70, .model_ready = 0x1CAF40, .side_of = 0x1C8C30, .throws = 0x1E47F0, .motion_put = 0x1E51E0, .joint_ready = 0x1DB670,
    .drawn_alone = 0x1DF7D0, .view_looks = 0x13A870, .turns = 0x1C52E0, .goes_on = 0x1C0190, .walks = 0x1D8AA0, .rides = 0x1D90D0, .stands = 0x1D7650, .flies = 0x1E2D20, .struck = 0x1BC990, .matrix_looks = 0x103810,
    .picture_kept = 0, .picture_drawn = 0,
    .weapon_back = {0x1DDC08, 0x1DDDA0}, .weapon_model = {18, 16},
    .look_on = ENTER(0x1E39F4), .ribbon_on = ENTER(0x1D62F8),
};

}  // namespace dw4ce::guests
