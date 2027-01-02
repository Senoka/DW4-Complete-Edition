#pragma once

#include "dw4ce.hpp"

#include "ps2/memory.hpp"

#include <cstdint>

// Dynasty Warriors 4 Complete Edition: where the program that runs has its things.
//
// Xtreme Legends (with the original game inside) and Empires come from the same source, compiled at different times: the same routines and records
// at other addresses, some with other registers. The code for battles (dw4ce_crowd, _squads, _far, _hidden, _models, _playlog) asks here().
// dw4ce_addresses.cpp has the table for Xtreme Legends and dw4ce_empires_addresses.cpp the one for Empires; what a hook goes on from stands there in
// ENTER(...), which native/port.sh reads for each program from its own files.
namespace dw4ce {

struct Addresses {
    // records
    std::uint32_t characters;         // the pointer to their table; the word behind it is how many there are, horses included
    std::uint32_t character_size, member_size;
    std::uint32_t squads;             // 0x68 bytes each
    std::uint32_t free_members;       // the head of the list of member records nobody has
    std::uint32_t players;            // the member records of the one or two players
    std::uint32_t flags;              // what kind of battle; kTwoPlayers
    std::uint32_t cells;              // the pieces of the level, 32 by 32 pointers
    std::uint32_t models, models_at;  // the records of what is drawn: their address, or where that is written
    // the picture
    std::uint32_t view_matrix;        // world to picture, 0x40 bytes per view: 0 one player, 1 and 2 the halves of two players
    std::uint32_t views, matrices;    // the records of the views, 0x100 bytes each, and all their matrices, 0x180 bytes of each kind
    std::uint32_t ahead_x, ahead_z;   // the way the first camera looks
    std::uint32_t view_far;           // how far one sees in each view, 36 bytes apart
    std::uint32_t packet;             // the drawing list being made, 0x20 bytes for each of two frames
    std::uint32_t lights;             // 0xA0 bytes, 4 floats each: the way the sun shines, its colour, the colour of the shade; then three more like these. The second player's behind them
    std::uint32_t stage_light;        // where the address of the stage's own light is written, the same 0xA0 bytes
    std::uint32_t place_kind;         // for each view: the kind of place its camera looks at (weather, fire)
    std::uint32_t place_rules;        // what the kinds do, 0x80 bytes each; bit 0x80: the light comes from the camera. 0: it is place_fire that does
    std::uint32_t place_fire;
    std::uint32_t simple_from;        // how far away objects of the land get their simpler model, 3,000 or 1,500 (dw4ce_objects.cpp)
    std::uint32_t clear_objects, clear_objects_count, draw_clear_objects;  // the half transparent ones of a view: up to 32 addresses, how many, and (view): draws them
    // routines of the game
    std::uint32_t goal_of;            // (member): where he belongs in his squad's formation
    std::uint32_t ground_at;          // (x, high up, z): the ground below
    std::uint32_t put_at;             // (member, x z)
    std::uint32_t wall_between;       // (x, z, x, z)
    std::uint32_t stick;              // (controller, 0 to 3: right stick across and down, left stick across and down): 0 to 255
    std::uint32_t sight;              // (view, from, to, where, which way it faces): whether something of the level is between; the last four are places in memory
    std::uint32_t view_turned;        // (view's record): the way it looks, worked out from its angles
    std::uint32_t stop_feet;          // (member, 0, 0.0, 0.0)
    std::uint32_t look_at_target;     // (member): is the one he goes for still the one to fight?
    // squads
    std::uint32_t squad_goes, squad_stays, squad_asked, squad_asked_again;
    int placed_member;                // a register
    // who fights whom
    // Every kind of soldier has a routine of its own: men on foot, officers, spearmen who fight in a line, officers on horses, archers
    std::uint32_t looks_back[5];      // where such a routine's look at the one he goes for is called from
    std::uint32_t wants_back[5];      // and the search for a new one: the same without the archers, and last by that look itself
    std::uint32_t target_found;
    std::uint32_t player_asked[2][2];  // the routines whose question about a player near by counts: from, to
    std::uint32_t circle_done;
    std::uint32_t strikes[2];         // the routine that lets a soldier strike: from, to
    std::uint32_t soldier_fights, other_fights, line_fights;
    std::uint32_t state_go_in;        // a soldier's state while he goes up to his enemy to strike
    std::uint32_t squad_kinds, squad_plans;               // for each side: which plan each squad is made by, and the plans (12 bytes, +6 the people)
    std::uint32_t morale, morale_side, morale_commander;  // 1 to 899 for each commander; how far apart the sides and the commanders are
    int other_member;                 // a register
    // room between people
    std::uint32_t next_body, next_pair;
    int body_kind;                    // a register
    // sound
    std::uint32_t sound_back[2];      // where a sound with a place in the battle is played from
    std::uint32_t sound_play[2];      // and the routine that plays it; 0: it goes into the queue below
    std::uint32_t sound_queue, sound_queued, sound_ready;
    std::uint32_t crowd_noise;
    // drawing
    std::uint32_t pose_half, pose_done;
    std::uint32_t pose_routine, pose_back, pose_last, pose_more;  // (number of the record): one person; where its loop goes on; the first number, and where stands what is added to it
    std::int32_t pose_skipped;        // cycles of the routine when it comes to its end from the hook at once
    int pose_record, pose_owner, pose_man;  // registers
    std::uint32_t person_left_out;
    int listed_place;                 // a register
    std::uint32_t effects, hit_before, hit_first, hit_noted;  // two pools of effects; where the game goes on about somebody one of them meets
    // horses (dw4ce_whistle.cpp)
    std::uint32_t horses;             // the pointer to their table; behind it how many there can be, and the number the first has as a character
    std::uint32_t last_horse;         // the place of the horse each player rode last, 0x30 bytes apart
    std::uint32_t horse_made;         // (which, place, place, angles): its number, 0xFF: no room
    std::uint32_t horse_gone;         // (number)
    std::uint32_t horse_cries;        // (3, sound, place)
    std::uint32_t motion_begins;      // (from which picture of it, motion, number)
    std::uint32_t pads;               // the buttons held on each controller, 0x1C0 bytes apart; 4 behind them those pressed just now
    // which motions a battle loads (dw4ce_fixes.cpp)
    std::uint32_t parry_wanted;       // where the loader goes on when somebody needs those for parrying
    // the log
    std::uint32_t stage, names;       // 0: not known
    std::uint32_t ground_head, ground_points;  // the ground of a stage (dw4ce_painted.cpp): how wide and how high it is, in fields of 500; its points
    std::uint32_t things, things_wide;  // what stands on it: for each part of the land a list; how many parts side by side, behind that one behind the other
};

extern const Addresses kXlAddresses;
namespace empires {
extern const Addresses kAddresses;
}

extern const Addresses *g_here;  // dw4ce.cpp sets it when a program starts
inline const Addresses &here() { return *g_here; }

constexpr std::uint32_t kTwoPlayers = 0x100;
constexpr std::uint32_t kSquadSize = 0x68, kSquadCount = 510;  // in both games: 0xCF30 bytes, 255 squads a side; in Empires the garrisons come late, from 355
constexpr std::uint32_t kGarrisons = 355;  // in Empires: from here on the guards of the bases
constexpr std::uint32_t kDrawingSize = 0x40;  // of a record of what is drawn

inline std::uint32_t character(std::uint32_t number) { return ps2::ld32(here().characters) + number * here().character_size; }
// Xtreme Legends: which moves and bodies a battle has loaded, and their tables, where mods/limits.txt ([kinds]) has moved them: room for every kind there is
// The last 1.5 MB of the memory are ours. Who has which piece of it stands here and nowhere else, so that no two take the same (2026-12-29: the life bars of the squads were first put where the
// bodies' tables lie, and everybody was gone from the picture)
namespace own {
struct Piece {
    std::uint32_t at, end;
};
constexpr Piece kSoldiersOfEmpires{0xF768000, 0xF780000};  // in Empires: the tables of moves, bodies and swinging hair with room for those of Samurai Warriors, the records
constexpr Piece kSoldiers{0xF780000, 0xF788000};  // the table of moves and the files of the soldiers of Samurai Warriors (dw4ce_swguards.cpp)
constexpr Piece kCommand{0xF788000, 0xF798000};  // the orders of the officers and the page for them (dw4ce_command.cpp)
constexpr Piece kSceneLines{0xF798000, 0xF7B6000};  // the dark edge of the lines in a scene without bars (dw4ce_camera.cpp)
constexpr Piece kClash{0xF7B6000, 0xF7B8000};  // the bar of a clash (dw4ce_clash.cpp)
constexpr Piece kUnits{0xF7B8000, 0xF7C0000};  // twelve more bodyguard units (dw4ce_guards.cpp)
constexpr Piece kEffects{0xF7C0000, 0xFE80000};  // Samurai Warriors' own effects (ps2/swfx.hpp), when they are there
constexpr Piece kGuests{0xFE80000, 0xFF00000}, kKinds{0xFF00000, 0xFF40000}, kLoot{0xFF40000, 0xFF70000}, kStage{0xFF70000, 0xFF80000}, kForce{0xFF80000, 0xFF90000}, kDw2{0xFF90000, 0xFFA0000}, kBars{0xFFA0000, 0xFFFF000}, kFps{0xFFFF000, 0x10000000};
constexpr std::uint32_t kStylesOfEmpires = kSoldiersOfEmpires.at, kReachesOfEmpires = kSoldiersOfEmpires.at + 0x3000, kBodiesOfEmpires = kSoldiersOfEmpires.at + 0x9000, kSwingsOfEmpires = kSoldiersOfEmpires.at + 0xB000;
constexpr Piece kAll[] = {kSoldiersOfEmpires, kSoldiers, kCommand, kSceneLines, kClash, kUnits, kEffects, kGuests, kKinds, kLoot, kStage, kForce, kDw2, kBars, kFps};
constexpr bool apart() {
    for (std::size_t i = 1; i < std::size(kAll); ++i)
        if (kAll[i].at < kAll[i - 1].end) return false;
    return true;
}
static_assert(apart());
}
namespace kinds {
constexpr std::uint32_t kPlace = own::kKinds.at, kShared2 = kPlace + 0x100, kShared = kPlace + 0x180, kMoves = kPlace + 0x200, kBodies = kPlace + 0x280;
constexpr std::uint32_t kMoveTable = kPlace + 0x1000, kFar = kPlace + 0x2000, kNear = kPlace + 0x5000, kMostMoves = 127, kMostBodies = 95;
// Which files each body is made of, 25 numbers, and how his hair and clothes swing. Behind the 71 of the game are the figures of the officer editor (72 to 77), so
// that all six can be in one battle (dw4ce_looks.cpp)
constexpr std::uint32_t kRowsWere = 0x319CE0, kRowSize = 50, kGameBodies = 71, kRows = kPlace + 0x10000, kFirstFigure = 72;
constexpr std::uint32_t kSwing = kPlace + 0x14000, kSwingSize = 144, kGameSwings = 160;  // a body from 44 on has the row 88 + its number
}
inline std::uint32_t member_record(std::uint32_t number) { return members() + number * here().member_size; }
inline std::uint32_t drawing_records() { return here().models ? here().models : ps2::ld32(here().models_at); }
inline bool two_players() { return ps2::ld32(here().flags) & kTwoPlayers; }
inline bool is_squad(std::uint32_t squad) { return squad >= here().squads && squad < here().squads + kSquadCount * kSquadSize; }

// What a member is doing: the low six bits of a byte. Xtreme Legends has nothing in the other two.
inline std::uint32_t state_of(std::uint32_t member) { return ps2::ld8(member + 8) & 0x3Fu; }
inline void set_state(std::uint32_t member, std::uint32_t state) { ps2::st8(member + 8, static_cast<std::uint8_t>((ps2::ld8(member + 8) & 0xC0u) | state)); }

}  // namespace dw4ce
