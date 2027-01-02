// Dynasty Warriors 4 Complete Edition: where Empires has what the characters of Samurai Warriors need (dw4ce_guest_where.hpp).

#include "dw4ce_addresses.hpp"
#include "dw4ce_guest_where.hpp"

namespace dw4ce::empires {

#define ENTER(address) address##u

const guests::Where kGuests{
    .records = 0x3C80F4, .record_size = 26, .record_weapon = 0x16, .first_player = 0x21F,
    .items = 0x3C84A0, .models = 0x5D7D60, .styles = 0x3800E0, .bodies = 0x37D560, .swing = 0x3C84DC, .files = 0x4B9AA0, .thrown = 0x3C84E8, .things = 0x3C7E88,
    .nothing = 0x82B,
    .held = 0x38E0,
    .duel = 8, .counter = 0x3C8098, .enough = 0x7E, .half_pictures = 2,
    .widths = 0x374C60, .letters = 0x374FE0, .mix = 0x37CEC0, .light = 0x37CF00, .name_room = 0x4BDD00, .name_picture = 0x4BE200,
    .side_matrices = {0x4C0AF0, 0x4C0670, 0x4C07F0, 0x4C01F0, 0x4C0970, 0x4C0370},
    .fog = 0x508F10,
    .file_queued = 0x130460, .freed = 0x12E700, .picture_sent = 0x1339F0, .picture_part = 0x1332F0, .model_ready = 0x1C93E0, .side_of = 0x1C6850, .throws = 0x1E2630, .motion_put = 0x1E3080, .joint_ready = 0x1D9AC0,
    .drawn_alone = 0x1DD9E0, .view_looks = 0x13AD90, .turns = 0x1C2AB0, .goes_on = 0x1BD800, .walks = 0x1D6C10, .rides = 0x1D7250, .stands = 0x1D5740, .flies = 0x1E09A0, .struck = 0x1BA330, .matrix_looks = 0x103810,
    .picture_kept = 0x1335D0, .picture_drawn = 0x133450,
    .weapon_back = {0x1DBF6C, 0x1DC048}, .weapon_model = {19, 16},
    .look_on = ENTER(0x1E155C), .ribbon_on = ENTER(0x1D4328),
};

}  // namespace dw4ce::empires
