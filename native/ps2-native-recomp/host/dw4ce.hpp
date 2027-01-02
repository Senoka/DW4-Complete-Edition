#pragma once

#include <cstddef>
#include <cstdint>
#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ps2 {
struct Cpu;
}

// Dynasty Warriors 4 Complete Edition: hooks into the game's code (dw4ce.cpp)
namespace dw4ce {

// What the pages of the Option menu set. The numbers here are the original game's: with all of them so it runs as it came on the disc.
constexpr int kMostSounds = 8, kMostReach = 4;
struct Settings {
    int level_view = 1;    // how far the level and the fog reach, 1 to 5 times the original distance
    bool steady_fog = false;  // fog, land and people go by the real distance from the player, not by how deep they lie along the camera's way (dw4ce_enhance.cpp, steady)
    int troop_view = 1;    // how far soldiers are drawn and squads are made, 1 to 5 times
    int detail = 1;        // up to where people far away keep all of their triangles, 1 to 4 times the distance dw4ce_models.cpp begins at, 5: everywhere
    int animation = 0;     // ANIMATION DETAIL, how often the pose of a soldier far away is worked out (dw4ce_far.cpp): 0 the usual, 1 to 3 less and less often and from nearer on, 4 in every picture
    int objects = 0;       // objects of the land with a simpler model: 0 they change at once and where the original does, 1 there but softly, 2 to 4 times as far away, 5: never
    int troops = 24;       // soldiers drawn at once, 24 to 384
    int squad = 0;         // people in a squad, leader included; 0: the original 4 to 6
    int power = 1;         // how many times the console's speed the emulated processor may have, 1 to 4
    int sounds = 1;        // how many times the original's sounds may play at once, 1 to kMostSounds
    int reach = 1;         // from how many times as far away as in the original sounds are heard, 1 to kMostReach
    bool crowded = false;  // no limit on the squads in one place, so none waits behind the front line
    int fov = 45;          // how wide the camera sees in battle, in degrees across a 4:3 picture: 45 (the original) to 90. 16:9 shows more at the sides
    int height = 0;        // how much higher the camera behind the player is, 0 (the original) to graphics::kHeights
    int filter = 0;        // how textures are read, 0 (the original) to graphics::kFilters
    // The effects (ps2/enhance.hpp), all 0 in the original: 0 to 3, sunbeams 0 or 1; shade is AMBIENT OCCLUSION, lens DEPTH OF FIELD, edges ANTI-ALIASING
    int shadows = 0, shadow_reach = 2, shade = 0, light = 0, surfaces = 0, glow = 0, colors = 0, sunbeams = 0, lens = 0, edges = 0;
    bool turn_lock = true; // an attack turns to the one it hits, whatever the stick says. Off: as in Empires, where the stick comes first (Xtreme Legends only)
    int upscaling = 0;     // how a picture smaller than the screen is enlarged: 0 plainly, 1 with AMD's FSR 1 (ps2/video.hpp)
    bool samurai = true;   // the characters of Samurai Warriors, when their files are there (dw4ce_dw5.cpp)
    bool skip_silent = true;  // SKIP SILENT SCENES: a scene with one of them in which he has no voice goes by as with START (dw4ce_silent.cpp)
    int whistle = 1;       // HORSE WHISTLE: the player's horse comes (dw4ce_whistle.cpp). 0 off, 1 with L3, 2 with up on the D-pad
    // from the lists of players (dw4ce_fixes.cpp)
    int names = 0;         // NAMES AND LIFE: 0 they come and go, 1 always, 2 always over those with a name (officers, captains, messengers), over the others when the player has them on (L2)
    bool ally_bars = false;  // ALLY BARS (dw4ce_bars.cpp): allied soldiers have life bars too
    bool bars_by_distance = false;  // names and life bars get smaller beyond the distance at which the original shows people, as the people do
    bool fps_shown = false;  // FPS DISPLAY: pictures a second and the longest of them, at the top
    bool locked = false;     // LOCKED CHARACTERS (dw4ce_unlock.cpp): earned as in Dynasty Warriors 4. A switch of the launcher
    bool morale_row = false; // MORALE: the stars beside the enemy's name at the top in one row with a line below, as in Dynasty Warriors 2
    int bars = 0;            // HEALTH BARS: 0 the game's, 1 one for a squad with a block for each who is left, 2 for everybody one like those of Dynasty Warriors 2
    bool musou_pause = true;  // MUSOU PAUSE: everything stands still for a moment when a player begins a Musou attack
    bool charge_reward = false;  // CHARGE REWARD: filling the Musou gauge by hand gives a bonus and some life
    bool defeat_scenes = true;  // DEFEAT SCENES, Xtreme Legends only: a scene when a well-known officer falls who is not the commander
    bool smart_cpu = false;  // SMARTER CPU: computer officers parry and finish their strings of blows
    bool fixes = true;     // BATTLE FIXES (on from the start since 2026-12-28, the owner's word): slips in the tables of moves, and whom a bolt of lightning finishes counts
    // a clash of two officers, weapons locked (dw4ce_clash.cpp)
    bool clash_bar = false;     // CLASH BAR: who is winning
    bool clash_camera = false;  // CLASH CAMERA: it goes around the two, as in Dynasty Warriors 3 (dw4ce_camera.cpp)
    bool clash_wave = false;    // CLASH SHOCKWAVE: the winner throws the others around them over
    bool scene_bars = true;     // SCENE BARS: the black bars above and below the scenes of the story, as in the original. Off: the picture goes on there (dw4ce_camera.cpp)
    bool gate_walls = true;     // GATE WALLS: a player does not get through the gates that reinforcements come from, as in the original. Off: he does, on foot and on a horse (dw4ce_gates.cpp)
    bool unique = false;   // the better known officers have the weapons and moves of characters that suit them (dw4ce_unique.cpp)
    // new ways to play, Xtreme Legends only
    bool loot = false, rare_loot = false;  // WEAPON LOOT, RARE WEAPON LOOT: weapons are found (dw4ce_loot.cpp), the 10th and 11th as well
    bool stage_choice = false;  // STAGE DIFFICULTY: in Free Mode the player says how hard the map is (dw4ce_stage.cpp)
    bool force = false;    // BODYGUARD FORCE: a force of several squads in place of the bodyguards (dw4ce_force.cpp)
    bool empires_force = false;  // the same in Empires, on top of what the player has there: a setting of its own (dw4ce_empires_force.cpp)
    int turn_speed = 100;  // how fast it does, in percent (graphics::kTurnSpeeds)
    int turn = 0;          // the right stick turns the camera; 2: with up and down the other way round
    bool center_attack = false;  // L1 brings the camera behind the player while he attacks
    bool center = false;   // guarding brings the camera behind the player also while running
    bool xbox = false;     // the buttons of an Xbox controller in the games' texts and pictures
    bool frame_skip = false;  // a computer that is too slow leaves pictures out and keeps the speed of the game, instead of going slower
    int fps = 0;           // FPS UNLOCK (ps2/between.hpp): pictures in between, 0 none (60 a second, as in the original), then the steps of graphics::kFps
    int full = 0;          // 1 full screen, 2 exclusive, as the window was when the settings were written last (full_screen.hpp)
    bool vsync = true;     // every picture waits for the screen's refresh. Off: it is shown at once, which may tear
    bool vulkan = false;   // which interface of the graphics card draws, from the next start on: Vulkan, or Direct3D 12
    bool original = false; // tests (DW4_ORIGINAL=1): none of the above counts
    bool operator==(const Settings &) const = default;
};
Settings &chosen();          // what the player has set: what the menus change and the file holds
const Settings &settings();  // what the game runs with: that, or the original game's while ORIGINAL GAME is on
int people_view();           // how many times farther than in the original people are drawn, never beyond the end of the fog
void settings_from_environment();               // DW4_LEVEL_VIEW, DW4_TROOP_VIEW, DW4_TROOPS, DW4_SQUAD, DW4_POWER, DW4_CROWDED, DW4_FOV, for tests: they win
void open_settings(const std::string &path);  // reads them from this file, where the Graphics page saves them from now on

void install(const std::string &program);  // once, after the boot program is known and before the game starts

// The Complete Edition is two programs in one: Xtreme Legends' with Dynasty Warriors 4 inside it, and Empires'. One of them runs at a time.
enum class Game { Other, Xl, Empires };
Game running();
bool complete_edition();     // started as the Complete Edition: both programs have the raised limits, and the menus lead from one to the other
bool has_empires();          // Empires' disc is there and its program is in the build
void start_empires();        // a moment after the call the other program runs (ps2/programs.hpp); this one waits in memory and goes on
void start_xl();             // from here when it is started again

struct Hook {
    std::uint32_t pc;
    std::uint32_t (*run)(ps2::Cpu &c);
};
// Empires' hooks and what is done for it every frame (dw4ce_empires.cpp)
namespace empires {
const Hook *hooks(std::size_t &count);
void starts();   // the program was just started, or a state of it was loaded
void every_frame();
}

// The four officers one can make, the same in both games (dw4ce_edited.cpp)
struct Made { std::uint32_t figure, voice, type, skill, colour, parts[4], moves; };  // what is chosen in the officer editor
constexpr std::uint32_t kMovesOf19 = 100;  // moves and weapon of one of the 19 of Samurai Warriors, in `moves` and on the editor's page: this and his number

namespace fps {  // how many pictures a second (dw4ce_fps.cpp)
void counted(double pictures, double longest_ms);  // from the window, once a second
std::uint32_t drawn(ps2::Cpu &);
}
namespace empires_editor {  // the weapons of the 19 in Empires' officer editor (dw4ce_empires_editor.cpp)
std::uint32_t reads_now(ps2::Cpu &), name_asked(ps2::Cpu &), moves_set(ps2::Cpu &), place_asked(ps2::Cpu &), figure_moves(ps2::Cpu &), figure_shown(ps2::Cpu &);
void begins(), offer();
}
namespace pause {  // SETTINGS in the pause of a battle (dw4ce_pause.cpp)
std::uint32_t asked(ps2::Cpu &), page(ps2::Cpu &), asked_empires(ps2::Cpu &), page_empires(ps2::Cpu &), drawn_empires(ps2::Cpu &);
bool drawn(const ps2::Cpu &), help_text(ps2::Cpu &);
void window(const ps2::Cpu &, std::uint32_t at, int x, int y, int w, int h);  // the dark window of either game
void forget();
extern const std::uint32_t kEmpiresPage, kEmpiresPicture;  // where it goes round in Empires (dw4ce_empires.cpp: the setup looks for such places there)
}
namespace unlock {  // characters are earned as in DW4 (dw4ce_unlock.cpp)
bool locked(std::uint32_t who);
std::uint32_t is_there(ps2::Cpu &), is_open(ps2::Cpu &), opens(ps2::Cpu &), opens_force(ps2::Cpu &), legend_opens(ps2::Cpu &), legend_chosen(ps2::Cpu &);
}
namespace xtreme {  // the saves of Xtreme Mode (dw4ce_xtreme.cpp)
std::uint32_t page(ps2::Cpu &), left(ps2::Cpu &);
void to_card(), gained_read();
bool plays_elsewhere(const std::function<bool(std::uint32_t, std::uint32_t)> &is_he);
}
namespace dw2 {  // the stages of Dynasty Warriors 2 (dw4ce_dw2.cpp)
int stage(), side();  // which of them is played, -1: none; and on which side
bool there();  // the player has the disc: the mode is in the menu
std::uint32_t choose(ps2::Cpu &), free_mode(ps2::Cpu &), results(ps2::Cpu &), mode_over(ps2::Cpu &);  // dw4ce_dw2_page.cpp
void every_frame(), won(), middle_saved(), chosen_in_menu(bool ours), forget();
bool help_text(ps2::Cpu &), page_open();
bool file(const ps2::Cpu &, std::uint32_t &number, std::uint32_t back), sky(ps2::Cpu &);
std::uint32_t name_text(ps2::Cpu &);
void given_back(), ground_said(const ps2::Cpu &);
std::uint32_t ways_in(ps2::Cpu &), gates_are(ps2::Cpu &), gates_loaded(ps2::Cpu &), gates_saved(ps2::Cpu &);     // the list of the places where people come in from outside
std::uint32_t may_enter(ps2::Cpu &), walks_to(ps2::Cpu &), comes_back(ps2::Cpu &), chooses_from(ps2::Cpu &), chosen_within(ps2::Cpu &), player_within(ps2::Cpu &),
    second_within(ps2::Cpu &), goes_within(ps2::Cpu &), may_be_target(ps2::Cpu &);  // how its armies march (dw4ce_dw2_pace.cpp)
void think_again(const ps2::Cpu &);   // whose way has filled up meanwhile
void fell(const ps2::Cpu &);
std::uint32_t begins(ps2::Cpu &), lines_hold(ps2::Cpu &), thing_hit(ps2::Cpu &), scene(ps2::Cpu &);
}
namespace figures { std::uint32_t lines_listed(ps2::Cpu &), part_placed(ps2::Cpu &), parts_placed(ps2::Cpu &); }  // dw4ce_figures.cpp

// Empires' officer editor inside Xtreme Legends' own (dw4ce_editor.cpp)
namespace editor {
constexpr std::uint32_t kFrontDepth = 0xFFB6;  // the page lies at this depth and the four below; nothing else on a menu does
bool on();
bool reads_now(ps2::Cpu &);
bool help_text(ps2::Cpu &);  // the line at the bottom of SELECT FILE, with Delete in it
bool question(std::uint32_t z, float x0, float y0, float x1, float y1);  // whether this is a piece of the question that is open over a page of the editor
std::uint32_t files_wanted(ps2::Cpu &), file_shown(ps2::Cpu &), file_chosen(ps2::Cpu &), file_input(ps2::Cpu &), page_wanted(ps2::Cpu &), page_begins(ps2::Cpu &), page_input(ps2::Cpu &),
    page_drawn(ps2::Cpu &), file_label(ps2::Cpu &), file_drawn(ps2::Cpu &), file_places(ps2::Cpu &), confirm_drawn(ps2::Cpu &), officer_made(ps2::Cpu &);
}

// The most famous of the officers as figures of Empires' editor (dw4ce_looks.cpp)
namespace looks {
std::uint32_t face_asked();  // the own face of whoever the select screen has just asked for, once
struct Shown { std::uint32_t body, figure, colour; std::uint8_t parts[4]; };
bool shown_as(std::uint32_t record, Shown &);
bool visit(const ps2::Cpu &, std::uint32_t n, float &x, float &z);
void as_they_were();
bool painted(std::uint32_t face, std::uint32_t file);  // the painting of the results that belongs to it
void battle(ps2::Cpu &, bool wanted);  // a battle is about to put together which bodies it needs
std::uint32_t parts_loaded(ps2::Cpu &), parts_placed(ps2::Cpu &), parts_freed(ps2::Cpu &), parts_drawn(ps2::Cpu &), model_asked(ps2::Cpu &), body_asked(ps2::Cpu &), face_sent(ps2::Cpu &), face_of_character(ps2::Cpu &), face_speaks(ps2::Cpu &);
std::uint32_t face_sent_of(ps2::Cpu &), face_asked(ps2::Cpu &), bar_wanted(ps2::Cpu &), bar_loaded(ps2::Cpu &), scene(ps2::Cpu &), talker_loaded(ps2::Cpu &), talker_edited(ps2::Cpu &), painting_edited(ps2::Cpu &), body_asked_empires(ps2::Cpu &);  // Empires
std::uint32_t face_of(std::uint32_t record), face_of_player(std::uint32_t portrait), face_of_number(std::uint32_t number), face_block(std::uint32_t face);  // portraits of their own; 0: none
}

// Objects of the land far away: when they get their simpler model, and how (dw4ce_objects.cpp)
namespace objects {
void forget(), every_frame();
std::uint32_t decided_xl(ps2::Cpu &), decided_empires(ps2::Cpu &), how_solid(ps2::Cpu &);
void draw_second(const ps2::Cpu &, std::uint32_t view);
}

// More memory when the console's is full (dw4ce_memory.cpp)
namespace reserve {
std::uint32_t made(ps2::Cpu &), wanted(ps2::Cpu &), wanted_anywhere(ps2::Cpu &), given(ps2::Cpu &), freed(ps2::Cpu &), patch_full(ps2::Cpu &);
std::uint32_t take(std::uint32_t size, std::uint32_t align);  // the place, 0: no room
void give(std::uint32_t at);                                           // and back
std::uint32_t pieces();                                              // how many are out
std::uint32_t file_queued(ps2::Cpu &), files_linked(ps2::Cpu &);
}

// The better known of the officers with arms of their own (dw4ce_unique.cpp)
namespace unique {
void now();                        // no battle is running: everybody as the setting says
void gained();                     // the values of the played officers were read: their weapons
std::uint32_t battle(ps2::Cpu &);  // a battle is about to put together which moves it needs
std::uint32_t weapon_hangs(ps2::Cpu &), figure_hangs(ps2::Cpu &), common_hangs(ps2::Cpu &);  // Xtreme Legends: in which hand the weapon is
std::uint32_t weapon_asked(ps2::Cpu &), weapon_held(ps2::Cpu &), weapon_equipped(ps2::Cpu &), plain_weapons(ps2::Cpu &);  // for the scenes of the story
}

namespace edited {
constexpr std::uint32_t kPlaces = 4, kShelf = 52;  // officers a game has at a time, and files there are
bool on_shelf(std::uint32_t file);                 // somebody is in it
std::string name_on_shelf(std::uint32_t file);
std::uint32_t file_at(std::uint32_t place);        // which file is in this place now
std::string name_in(std::uint32_t place);          // who stands there
std::array<std::uint8_t, 64> person(std::uint32_t file);  // as Xtreme Legends has him
std::uint32_t in_story(std::uint32_t story);       // who plays this one on the card: 0x80 and his file, or 0
constexpr std::uint32_t kNobody = 0xFFFF;
std::uint32_t officer_in_story(std::uint32_t story, std::uint32_t player);  // or the record of one of the game's own officers, or kNobody
void turn_page(ps2::Cpu &, int way);               // of SELECT FILE
void bring_back(ps2::Cpu &, std::uint32_t number, std::uint32_t note);  // who plays goes on: 0x80 and his file, or 0 when that is not known
void middle_goes_on(ps2::Cpu &, std::uint32_t player, std::uint32_t number);
std::uint32_t story_goes_on(ps2::Cpu &), middle_asked(ps2::Cpu &), xtreme_asked(ps2::Cpu &);
std::uint32_t bring(ps2::Cpu &, std::uint32_t place, std::uint32_t file);  // into this place, or he is in another one already: that one
void changed(std::uint32_t place, std::uint32_t from);  // somebody who was there has been made anew: he keeps what he has gained
void write_made(std::uint32_t at, std::uint32_t slot, const Made &);  // the 64 bytes of an officer, his name in them already
std::uint32_t moves_of(std::uint32_t slot);        // as his editor shows them: whose they are, or kMovesOf19 and the number of one of the 19, whether their disc is there or not
std::uint32_t of_19_in_empires(std::uint32_t at);  // of his 24 bytes there: 1 to 19, 0 none
void mark_in_empires(std::uint32_t at, std::uint32_t of_19);
std::uint32_t plain_of_19(std::uint32_t which);    // the moves he has without them
std::uint32_t weapon_of_19(std::uint32_t number);  // of 42 to 45: the kind of his weapon if it is that of one of the 19 who are there now, else 0
void starts(bool empires);      // this program begins, or goes on
void forget();                  // a state was loaded
void main_menu(ps2::Cpu &);     // of Xtreme Legends
void taken_xl(std::uint32_t save);  // Xtreme Legends takes a save, or goes back to the last one
void written_xl(ps2::Cpu &);    // it packs one
void arm_in_empires(std::uint32_t place, bool with);  // his record there: with the weapon of the 19 he has, if he has one, or with the plain one
std::uint32_t unpacked_in_empires(ps2::Cpu &);
std::uint32_t entry_chosen(ps2::Cpu &), taken_empires(ps2::Cpu &), taken_back(ps2::Cpu &), written_empires(ps2::Cpu &), mode_begins(ps2::Cpu &), voice_unpacked(ps2::Cpu &), empires_files(ps2::Cpu &), voice_named(ps2::Cpu &);
bool opens_editor(ps2::Cpu &);
}

std::string speed_text();                  // how fast the battle ran since the last call, for the window's title; empty outside a battle
void every_frame();                        // at every vertical blank, on the emulation thread, before the pads are read

// CPU POWER in percent of the console's processor. The highest step is as much as the game needs: 4 times was not enough for 400 people in one passage (the owner's quick save of
// 2026-12-29: 100 of 120 pictures at 4 times, all of them from 5 times on), and what it does not need costs nothing
constexpr int ee_percent(int power) { return power >= 4 ? 1600 : power * 100; }

// The rows of our settings, in both games (dw4ce_menu.cpp): those of the two GRAPHICS pages, the others stand on the games' own pages
namespace graphics {
enum Row { to_camera, to_detail, to_effects, to_system,                                                                                              // GRAPHICS opens with these: Cross opens the page
           field_of_view, camera_height, turn_camera, turn_speed, center_camera, attack_centering, scene_bars, camera_defaults,                                      // the camera
           level_view, troop_view, steady_fog, soldiers, detail_distance, animation_detail, scenery_detail, texture_filter, detail_defaults,                                           // how much there is to see
           effects, fx_shadows, fx_reach, fx_shade, fx_light, fx_surfaces, fx_glow, fx_sunbeams, fx_lens, fx_colors, fx_edges, fx_defaults,              // the effects
           resolution, upscaling, aspect, full_view, vsync, fps_unlock, frame_skip, renderer, cpu_power, buttons, screen_defaults,                       // the screen and the PC
           gate_walls, horse_whistle, musou_pause, charge_reward, battle_fixes, clash_bar, clash_camera, clash_shockwave,                                // MISCELLANEOUS, which a row of SETTINGS opens
           turn_lock, defeat_scenes, misc_defaults,                                                                                                      // (the first two in Xtreme Legends only)
           skip_silent_scenes, samurai_defaults,                                                                                                         // SAMURAI WARRIORS, a row of OPTION when its disc is there
           squad_size, mass_battles, unique_officers, smarter_cpu, to_misc,                                                                              // the battle, on the games' own pages
           names_and_life, health_bars, ally_bars, bars_by_distance, enemy_morale,
           weapon_loot, rare_weapon_loot, stage_difficulty, bodyguard_force,                                                                             // in Xtreme Legends only
           sounds_at_once, sound_distance,
           fps_display, last_row = fps_display };  // only on the page in the pause (dw4ce_pause.cpp), OPTION has no row left
constexpr int kFirst[] = {to_camera, field_of_view, level_view, effects, resolution, gate_walls, skip_silent_scenes, squad_size}, kPages = 5, kMisc = 5, kSamurai = 6, kAllRows = squad_size, kMostRows = resolution - effects;  // where each page begins; the pages of GRAPHICS, and the two beside them; the longest one
constexpr int page_of(int row) { return row >= skip_silent_scenes ? kSamurai : row >= gate_walls ? kMisc : row >= resolution ? 4 : row >= effects ? 3 : row >= level_view ? 2 : row >= field_of_view ? 1 : 0; }
constexpr int first_of(int page) { return kFirst[page]; }
constexpr int rows_of(int page) { return kFirst[page + 1] - kFirst[page]; }    // the last is DEFAULT, but not on the first page
static_assert(kMostRows >= rows_of(1) && kMostRows >= rows_of(2) && kMostRows >= rows_of(4) && kMostRows >= rows_of(kMisc) && kMostRows >= rows_of(kSamurai));
bool absent(int row);  // Empires has no such row
bool samurai_section();  // the page SAMURAI WARRIORS: at least one of them is there
bool samurai_page();     // Xtreme Legends: it is on the screen
constexpr bool leads(int row) { return row <= to_system; }                     // it opens a page
constexpr bool resets(int row) { return row == camera_defaults || row == detail_defaults || row == fx_defaults || row == screen_defaults || row == misc_defaults || row == samurai_defaults; }
inline int next_row(int row, int way) {                                        // the one below (1) or above (-1), round the page
    const int page = page_of(row), rows = rows_of(page);
    do row = first_of(page) + (row - first_of(page) + way + rows) % rows;
    while (absent(row));
    return row;
}
constexpr int other_page(int row, int way) {                                   // the row beside it on the next one (1) or the one before (-1); the first page is not among them
    const int from = page_of(row);
    if (!from || from >= kMisc) return row;
    const int to = (from - 1 + way + kPages - 1) % (kPages - 1) + 1, at = row - first_of(from), last = rows_of(to) - 1;
    return first_of(to) + (resets(row) || at > last ? last : at == last ? last - 1 : at);
}
constexpr const char *kPageNames[] = {"", "Camera", "Detail", "Effects", "System", "", ""};
constexpr int kTurnSpeeds[] = {50, 75, 100, 150, 200, 300}, kTurnSteps = 6;     // TURN SPEED in percent; 100 is what it was before there was a choice
int turn_step();
constexpr int kFilters = 5;       // steps of the texture filter above the original's: blended levels, then 2, 4, 8 and 16 places along a slant
inline std::uint32_t filter_places(int step) { return step <= 0 ? 0u : 1u << (step - 1); }
inline std::string picture_size(int times) { return std::to_string(640 * times) + " x " + std::to_string(448 * times); }  // the console's picture has 640 x 448 dots; battles draw every second row of it in turn
constexpr int kLevels = 3;        // of an effect, besides off
constexpr int kFps[] = {60, 120, 180, 240, 480}, kFpsSteps = 4;  // pictures a second, at most; more than 480 it cannot do (between::kMostPictures)
int fx_level(int row);            // where an effect stands
bool switched_on(int row);        // a row of a battle setting that is on or off
bool fx_switch(int row);          // it can only be on or off
int smooth_edges_were(Settings s);
std::string effects_text();       // for the log
constexpr int kHeights = 3;       // how many steps the camera can go up
constexpr int kFov = 45, kFovStep = 5, kFovMost = 90;
int animation_step();             // ANIMATION DETAIL from the least (0) to the most (4): the numbers in the file have another order, 0 is the usual
int troop_step(), troop_steps(), fov_step(), fov_steps(), squad_step(), scale();  // where the settings stand
bool wide();                      // the picture is 16:9
bool off(int row);                // DW4_ORIGINAL=1 (tests) and the row has no say: drawn in grey
bool change(int row, int step);   // whether there was anything to change
bool set_defaults(int row);       // those of the GRAPHICS page with this DEFAULT; the first two not while ORIGINAL GAME is on, like the next two
void set_battle_defaults();       // those of the rows on the games' own SETTINGS page
void set_sound_defaults();        // those of the rows on the SOUND page
std::string description(int row);
void measure_descriptions(const std::function<int(const std::string &)> &width, int most);  // a test
void save();  // to the settings file
}

// The camera's field of view and the 16:9 picture (dw4ce_camera.cpp)
namespace camera {
void input(const ps2::Cpu &c, std::uint32_t man, bool guard_begins, bool guards, std::uint32_t pad);  // a player's character gets his (CENTER CAMERA, TURN CAMERA)
void raise(const ps2::Cpu &c, std::uint32_t view);      // the matrices of a view are about to be made
void view_made(const ps2::Cpu &c, std::uint32_t view);  // they have been made
void land(std::uint32_t view, std::uint32_t clip, std::uint32_t to_screen);  // the land got its copy of them
std::uint32_t angle_wanted(ps2::Cpu &), follows(ps2::Cpu &), follows_attack(ps2::Cpu &), ending_view(ps2::Cpu &);
std::uint32_t scene_lines(ps2::Cpu &);  // SCENE BARS: a hook
bool clash_before(std::uint32_t view, bool going);  // CLASH CAMERA: the game is about to move this view's camera, which gets its own place back; whether there is anything to do behind that
void clash_after(const ps2::Cpu &c, std::uint32_t view, std::uint32_t man, bool going);
}

// Shadows, light and the like (dw4ce_enhance.cpp; the work itself is the engine's, ps2/enhance.hpp)
// The buttons of an Xbox controller in place of the PS2 pad's (dw4ce_icons.cpp)
namespace icons {
void start();
void every_frame();
}

namespace enhanced {
void every_frame();
bool on();
std::uint64_t view_number(std::uint32_t view);  // what the drawing list says where the land of a view is drawn and its people begin
}

// STEADY FOG (dw4ce_enhance.cpp): how foggy a place is and who is drawn does not change when the camera only turns
namespace steady {
bool fog(std::uint32_t view, float (&from)[3], float &add, float &by, float &more);  // whether it is on in a view: the place, and add + by / (distance + more)
void view_begins(std::uint32_t view);                                      // the fog of a view is about to be made, and nothing of it is drawn yet
bool land_far(std::uint32_t view, float &far);                             // how far along the camera's way pieces of the land are wanted; false: as ever
bool person_far(ps2::Cpu &c, std::uint32_t view, std::uint32_t where, bool stays);  // the same for somebody: f21 how deep he is becomes how far, f0 up to where people are. `where`: his place in memory; stays: he is drawn already
}

// The flat pictures of a 16:9 picture: menus and displays (dw4ce_wide.cpp)
namespace layout {
void start();
void every_frame();
}

// The hooks of the page in Xtreme Legends, and of the Settings page with its two new rows, SQUAD SIZE and MASS BATTLES
namespace menu {
void every_frame();
std::uint32_t rows_made(ps2::Cpu &), row_count_v0(ps2::Cpu &), row_count_a1(ps2::Cpu &), row_search(ps2::Cpu &), list_labels(ps2::Cpu &), list_tenth(ps2::Cpu &),
    list_glow(ps2::Cpu &), chosen(ps2::Cpu &), title(ps2::Cpu &), input(ps2::Cpu &), glow(ps2::Cpu &), events_places(ps2::Cpu &), icon(ps2::Cpu &), draw(ps2::Cpu &);
}

// The hooks of the Sound page there: two more rows, SOUNDS AT ONCE and SOUND DISTANCE
namespace sound_page {
std::uint32_t opens(ps2::Cpu &), opened(ps2::Cpu &), down(ps2::Cpu &), up(ps2::Cpu &), defaults(ps2::Cpu &), input(ps2::Cpu &), glow(ps2::Cpu &), draw(ps2::Cpu &),
    test_drawn(ps2::Cpu &), leaves(ps2::Cpu &);
}

// The main menu: the original's modes from the start, and EMPIRE MODE (dw4ce_mainmenu.cpp)
void battle_is_over();  // the main menu begins: nothing of a battle is remembered any more (dw4ce.cpp)

namespace main_menu {
std::uint32_t logos(ps2::Cpu &), original_loaded(ps2::Cpu &), entries_made(ps2::Cpu &), labels_drawn(ps2::Cpu &), unknown_mode(ps2::Cpu &), work_area(ps2::Cpu &), exit_chosen(ps2::Cpu &);
}

// The tables of people of the battle that runs (dw4ce.cpp)
constexpr std::uint32_t kNobody = 255, kNumbers = 512;
std::uint32_t members();                           // the first member record
std::uint32_t people();                            // how many characters there can be, horses not counted
std::uint32_t character_of(std::uint32_t member);  // the number of a member's character; kNobody: not a member
std::uint32_t people_room(bool two_players, bool both_sides);  // how many may be on the field, of one side or of both
std::uint32_t player_input(ps2::Cpu &);            // a hook: a player in control

// L3 calls the player's horse (dw4ce_whistle.cpp)
namespace whistle {
void input(const ps2::Cpu &c, std::uint32_t man, std::uint32_t buttons, std::uint32_t player_record);  // a player in control
std::uint32_t horse_moves(ps2::Cpu &);  // a hook: one horse is about to be moved on
void forget();                          // a battle is over, or a state was loaded
}

// What players have wished for, and slips of the original (dw4ce_fixes.cpp)
namespace land {  // which parts of the land are in view: dw4ce_land.cpp
std::uint32_t row(ps2::Cpu &), box_drawn(ps2::Cpu &), box_seen(ps2::Cpu &), row_empires(ps2::Cpu &), box_drawn_empires(ps2::Cpu &), box_seen_empires(ps2::Cpu &);  // hooks
std::uint32_t strip_two(ps2::Cpu &), strip_one(ps2::Cpu &);  // hooks
}
namespace fixes {
bool bars_chosen(std::uint32_t player);  // whether he has names and life bars switched on with L2, whatever NAMES AND LIFE makes of it
std::uint32_t defeat_told(ps2::Cpu &), duel_over(ps2::Cpu &);  // DEFEAT SCENES
std::uint32_t how_solid(ps2::Cpu &), styles_joined(ps2::Cpu &), parry_loaded(ps2::Cpu &), musou_begun(ps2::Cpu &), gauge_moves(ps2::Cpu &), bolt_thrown(ps2::Cpu &), bolt_made(ps2::Cpu &), somebody_finished(ps2::Cpu &), thing_hits(ps2::Cpu &), blow_meets(ps2::Cpu &), sign_seen(ps2::Cpu &);  // hooks
void every_frame();
void forget();   // a battle is over
void loaded();   // a state was loaded
}

// How often the game itself has moved on while somebody was in control, and the frame it did so last
void game_moves(std::uint64_t &moves, std::uint64_t &last);
std::vector<std::pair<std::uint32_t, double>> thread_times();  // the processor time of every thread of this program so far, in ms

// Who keeps the graphics card busy (dw4ce_card.cpp)
namespace card {
void look();
bool answered(int &ours, int &others);  // in percent of a second
}

// The log of how the battles went (dw4ce_playlog.cpp)
namespace playlog {
void start(const std::string &folder);  // empty: only when DW4_PLAY_LOG asks for it
void battle_made();
void program(const char *name);  // another program was started
void forget();  // after a state was loaded
void every_frame();
void marked(const std::string &folder, bool hanging);  // a problem report is being written into this folder
}

// People close to the camera are cut away where the original does (dw4ce_near.cpp)
namespace near_people {
std::uint32_t program_started(ps2::Cpu &);
}

// Soldiers far away (dw4ce_far.cpp)
namespace far_people {
void forget();  // after a state was loaded
void report();  // for DW4_COUNT
std::uint32_t new_turn(ps2::Cpu &), pose_wanted(ps2::Cpu &), pose_next(ps2::Cpu &);
}

// Fewer triangles for people far away (dw4ce_models.cpp)
namespace far_models {
void forget();       // a battle begins or a state was loaded
void every_frame();
void view_begins(std::uint32_t view);
void report();       // for DW4_COUNT
std::uint32_t model_drawn(ps2::Cpu &);
void weapon_drawn(ps2::Cpu &);  // in front of his weapons: s1 the one in the right hand, s0 in the left, 0: none
}

// People behind walls (dw4ce_hidden.cpp)
namespace hidden {
void forget();  // after a state was loaded
void look();    // once per frame: who is hidden
void report();  // for DW4_COUNT
void totals(std::uint64_t &drawn, std::uint64_t &left_out);  // models since the start
bool from_everyone(std::uint32_t record);  // the person of a drawing record is hidden in every view he is in
std::uint32_t people_begin(ps2::Cpu &), person_listed(ps2::Cpu &), sun_asked(ps2::Cpu &), sun_laid(ps2::Cpu &);
void tell(const std::pair<std::uint32_t, std::uint64_t> *writes, std::uint32_t count);  // registers of our own, into the drawing list
}

// Which squads are on the field, and where their people appear (dw4ce_squads.cpp)
namespace squads {
void forget();  // after a state was loaded
std::uint32_t kept(ps2::Cpu &), wanted(ps2::Cpu &), wanted_again(ps2::Cpu &), placed(ps2::Cpu &), made(ps2::Cpu &);
}

// Every officer as a playable character (dw4ce_officers.cpp)
namespace officers {
constexpr std::uint32_t kEach = 0x100;                     // on the character select screen: this and the number of an officer's record is that officer
std::uint32_t kingdom(std::uint32_t record);               // 0 Wei, 1 Wu, 2 Shu, 3 others, 4 nobody to play
constexpr std::uint32_t kNoForce = 9;
std::uint32_t force(std::uint32_t record);                 // 0 to 2 as above, 3 Dong Zhuo, 4 Lu Bu, 5 Yuan Shao, 6 Yellow Turbans, 7 Nanman, 8 none of these, kNoForce nobody to play
void gained_ready();                                       // the file with what officers and the 19 have gained is read when somebody asks the first time: now somebody does
void choose(std::uint32_t player, std::uint32_t record);  // 47 for the first player and 48 for the second mean this officer from now on
std::uint32_t chosen_by(std::uint32_t player);
std::uint32_t record_wanted(ps2::Cpu &), gained_wanted(ps2::Cpu &), edited_wanted(ps2::Cpu &), force_wanted(ps2::Cpu &), valid_battle(ps2::Cpu &), valid_mode(ps2::Cpu &),
    valid_1f80(ps2::Cpu &), valid_2493(ps2::Cpu &), valid_2cf3(ps2::Cpu &), valid_2eb5(ps2::Cpu &), valid_portrait(ps2::Cpu &), painting_wanted(ps2::Cpu &),
    rank_entered(ps2::Cpu &), rank_asked(ps2::Cpu &), rankings_sheet(ps2::Cpu &), challenge_results(ps2::Cpu &), versus_painting(ps2::Cpu &), versus_name(ps2::Cpu &), story_shown(ps2::Cpu &), story_named(ps2::Cpu &), xtreme_ranked(ps2::Cpu &), name_written(ps2::Cpu &), names_written(ps2::Cpu &), painting_loaded(ps2::Cpu &), xtreme_new(ps2::Cpu &), xtreme_table(ps2::Cpu &), xtreme_of(ps2::Cpu &), xtreme_player(ps2::Cpu &), xtreme_start(ps2::Cpu &),
    valid_results(ps2::Cpu &), player_set(ps2::Cpu &), place_wanted(ps2::Cpu &), place_aside(ps2::Cpu &),
    players_back(ps2::Cpu &), continue_first(ps2::Cpu &), continue_second(ps2::Cpu &), continue_shows(ps2::Cpu &), voice_head(ps2::Cpu &), voice_sound(ps2::Cpu &), duel_line(ps2::Cpu &), own_line(ps2::Cpu &), own_line_said(ps2::Cpu &), cry(ps2::Cpu &), begins_new(ps2::Cpu &), from_card(ps2::Cpu &), from_last(ps2::Cpu &), to_card(ps2::Cpu &);
// what they have from Empires: moves and voices (dw4ce_officer_moves.cpp)
bool begins_with(std::uint32_t name, std::uint8_t (&values)[4]);  // life, Musou, attack and defence; false: Empires does not have him
bool own_cries(std::uint32_t voice), cries_loaded(std::uint32_t voice);
std::uint32_t cries_description(ps2::Cpu &, std::uint32_t voice), cries_sound(ps2::Cpu &, std::uint32_t voice);
void line_said(std::uint32_t number);  // for the log
std::uint32_t moves_wanted(ps2::Cpu &), rank_of(ps2::Cpu &), file_wanted(ps2::Cpu &), file_freed(ps2::Cpu &), event_next(ps2::Cpu &);
// the pictures of them where the game has some of its 42 only (dw4ce_officer_painting.cpp, dw4ce_officer_names.cpp)
constexpr std::uint32_t kRankPlaces = 50, kXtremePlaces = 10, kAllPlaces = kRankPlaces + kXtremePlaces;  // five rankings of ten, and behind them that of the Xtreme mode
bool speaks_as_officer(std::uint32_t player);                 // one of them, or an edited officer with one of their voices
bool officer(std::uint32_t number);                             // 47 or 48
std::uint32_t record_of_player(std::uint32_t number), name_of(std::uint32_t record), portrait_of(std::uint32_t record);
constexpr std::size_t kXtremeKept = 300 * 24 + 4;                   // what they have in the Xtreme mode, and who plays it
void xtreme_kept(std::uint8_t *to), xtreme_keep(const std::uint8_t *from);
std::uint32_t xtreme_file_of(const std::uint8_t *kept);
std::uint32_t xtreme_number(), xtreme_record(), xtreme_file();  // who plays the Xtreme mode: his number, and which officer if he is one
std::uint32_t rank_record(std::uint32_t place);                 // which officer is at this place
void set_rank_record(std::uint32_t place, std::uint32_t record);
constexpr std::uint32_t kMadeHere = 0x8000;                     // instead of a record: somebody of the editor, and then who he was
struct RankMade {
    std::string name;
    std::uint32_t face = 0;
    bool operator==(const RankMade &) const = default;
};
RankMade rank_made(std::uint32_t place);
std::uint32_t xtreme_rank_face(std::uint32_t place);  // the portrait of who is there, if he is one of ours, or 0
void set_rank_made(std::uint32_t place, const RankMade &);
inline bool made(std::uint32_t number) { return number - 42 < 4; }  // the officers of the editor who are in use
void draw_versus_name(std::uint32_t number, std::uint32_t pixels);
void draw_eyes(std::uint32_t portrait, std::uint32_t strip, std::uint32_t palette);
const std::vector<std::array<std::uint8_t, 4>> *large_face(std::uint32_t portrait);  // three times as large, or null
// the list of them on the character select screen (dw4ce_officer_list.cpp)
std::uint32_t row_turns(ps2::Cpu &), select_begins(ps2::Cpu &), lists_made(ps2::Cpu &), select_input(ps2::Cpu &), figure_wanted(ps2::Cpu &), figure_ordered(ps2::Cpu &), figure_waits(ps2::Cpu &),
    page_input(ps2::Cpu &), looks_asked(ps2::Cpu &), panel_filled(ps2::Cpu &), bar_filled(ps2::Cpu &), looks_before(ps2::Cpu &), points_filled(ps2::Cpu &), page_filled(ps2::Cpu &), choice_made(ps2::Cpu &), stays_dark(ps2::Cpu &), figure_made(ps2::Cpu &), figure_costume(ps2::Cpu &), figure_parts(ps2::Cpu &), figure_parts_gone(ps2::Cpu &), help_line(ps2::Cpu &), figures_drawn(ps2::Cpu &);
}

// Large squads (dw4ce_crowd.cpp)
namespace crowd {
void every_frame();
bool snapshot(std::vector<std::uint32_t> &out);  // everybody at this moment, for native/tools/crowd.py
std::string morale_report();                      // each commander's morale and how many have fallen, for the logs
std::uint32_t sound_at(ps2::Cpu &), sound(ps2::Cpu &), sounds_sent(ps2::Cpu &), noise(ps2::Cpu &), push_all(ps2::Cpu &), push_one(ps2::Cpu &), push_pair(ps2::Cpu &),
    morale_changes(ps2::Cpu &), target_kept(ps2::Cpu &), target_new(ps2::Cpu &), was_hit(ps2::Cpu &), is_hit(ps2::Cpu &), none_hit(ps2::Cpu &), player_near(ps2::Cpu &), circle_starts(ps2::Cpu &), circle_goes_on(ps2::Cpu &), strike(ps2::Cpu &), contact_soldier(ps2::Cpu &), contact_other(ps2::Cpu &), contact_line(ps2::Cpu &);
}

}
