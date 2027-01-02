#pragma once
// Where the two games have what the characters of Samurai Warriors need (dw4ce_dw5.cpp, _swmoves, _swfx, _swslow), beside what dw4ce_addresses.hpp has already.
// dw4ce_guest_where.cpp has the table of Xtreme Legends and dw4ce_empires_guest_where.cpp the one of Empires: the same routines and records at other addresses.

#include "dw4ce.hpp"

#include <cstdint>

namespace dw4ce::guests {

struct Where {
    // the records of all officers: the pointer to them, how large one is, where the kind of weapon stands in it; the records of the two players in a battle follow from `first_player` on (0: it is asked, 4 before their number)
    std::uint32_t records, record_size, record_weapon, first_player;
    std::uint32_t items, models, styles, bodies, swing, files, thrown, things;  // pointers: weapons, how hair and clothes swing, what attacks throw, what flies now; tables: moves, bodies, files (sector and size)
    std::uint32_t nothing;                                                   // the number that stands for no file
    std::uint32_t held;                                                      // of what is drawn of somebody: the boxes of his weapon; 8 behind them the models
    std::uint32_t duel, counter, enough, half_pictures;                      // flags and the count with which a standstill is over
    std::uint32_t widths, letters, mix, light, name_room, name_picture;      // the font; two matrices for a thing that lies by itself; where a name is painted; the picture of all names
    std::uint32_t side_matrices[6];                                          // of each view, 0x40 bytes: where it looks, with the room beside the picture, to its edges, its dots, all in one, and how it is turned
    std::uint32_t fog;                                                       // of each view, 0x24 bytes
    // routines
    std::uint32_t file_queued, freed, picture_sent, picture_part, model_ready, side_of, throws, motion_put, joint_ready, drawn_alone, view_looks, turns, goes_on, walks, rides, stands, flies, struck, matrix_looks;
    std::uint32_t picture_kept, picture_drawn;                               // (place, picture, where, where its colours), (drawing list, place): a picture that goes to the card with the drawing. Empires only
    std::uint32_t weapon_back[2];                                            // where the routine that draws a weapon goes back to
    int weapon_model[2];                                                     // and the register with the model then
    std::uint32_t look_on, ribbon_on;                                        // where the game goes on with a thing's look, behind a ribbon
};
extern const Where kXl;
}

namespace dw4ce::empires {
extern const guests::Where kGuests;
}

namespace dw4ce::guests {
inline const Where &at() { return running() == Game::Empires ? empires::kGuests : kXl; }
}
