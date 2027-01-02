// The GRAPHICS page of the game's Option menu.
//
// The Option menu is the overlay OVL_OPT.BIN (0x61A800). It gets one more row, GRAPHICS, below SCREEN ADJUST: state 11 of the menu. The
// page itself is the game's own SETTINGS page (0x62C320) with other rows: its fades, sword, title bar, glow and help line are the game's
// code; the hooks here give it our rows, our input and our pictures. The lettering is native/mods/build_menu.py's, made from the menu's
// own pictures and loaded with the program at 0x05000000. Without it (another program) the menu stays the original one.
//
// The menu's SETTINGS page stays the game's own and gets three rows more below EVENTS, ORIGINAL GAME, SQUAD SIZE and MASS BATTLES; its SOUND page
// (0x62E000) gets one, SOUNDS AT ONCE, below the volume of the sound effects.
//
// ORIGINAL GAME is one switch that stands on two pages. While it is on settings() are the original game's numbers and the rows that would change them
// are grey; what the player had set stays in chosen() and in the file, and counts again when it is switched off.
//
// GRAPHICS opens with four names, CAMERA, DETAIL, EFFECTS and SYSTEM, each a page of its own: Cross opens it, Triangle goes back, L1 and R1 go on to the next one.
//
// SAMURAI WARRIORS is a row of the list as well, below GRAPHICS, state 9 (the game's list never has that one). It is there only when something from that disc is (samurai_section), and its page is
// made like those of GRAPHICS.
//
// What the rows mean and say (namespace graphics) is the same in Empires, whose page is in dw4ce_empires_menu.cpp.

#include "dw4ce.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_screens.hpp"
#include "full_screen.hpp"

#include "ps2/between.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iterator>
#include <numeric>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce {

using namespace ps2;

// ---------------------------------------------------------------- the settings file
namespace {
std::string g_file;
constexpr int kTroops[] = {24, 32, 48, 64, 96, 128, 192, 256, 320, 384};
constexpr int kSquads[] = {0, 10, 20};
// Battles that are larger than the original's need more sounds at once than it can play: they go up together, and SOUNDS AT ONCE can still be set back
bool larger(const Settings &s) { return s.troops > 24 || s.squad > 0; }
// And with more than the original's to work out its processor is too slow, so CPU POWER goes up as well
bool heavier(const Settings &s) { return larger(s) || s.level_view > 1 || s.troop_view > 1; }
constexpr int kMorePower = 4;
}

namespace graphics {

static bool settings_held() { return chosen().original; }

int troop_step() {
    int best = 0;
    for (int i = 0; i < static_cast<int>(std::size(kTroops)); ++i)
        if (kTroops[i] <= settings().troops) best = i;
    return best;
}
constexpr int kAnimation[] = {3, 2, 1, 0, 4}, kAnimations = 5;
int animation_step() { return static_cast<int>(std::find(kAnimation, kAnimation + kAnimations - 1, settings().animation) - kAnimation); }
int troop_steps() { return static_cast<int>(std::size(kTroops)); }
int fov_steps() { return (kFovMost - kFov) / kFovStep + 1; }
int fov_step() { return (settings().fov - kFov) / kFovStep; }
bool wide() { return widescreen_wanted() && !settings_held(); }
bool absent(int row) { return running() == Game::Empires && (row == turn_lock || row == defeat_scenes); }
static std::uint64_t g_samurai_drawn = 0;
bool samurai_page() { return g_samurai_drawn && ps2::frame_count() - g_samurai_drawn < 4; }
bool samurai_section() {
    for (std::uint32_t k = dw5::kOfDw5; k < dw5::kMen; ++k)
        if (dw5::present(k)) return true;
    return false;
}
bool off(int row) { return (row == fx_reach && !settings().shadows) || (row == turn_speed && !settings().turn) || settings_held() && !leads(row) && row != resolution && row != upscaling && row != full_view && row != vsync && row != frame_skip && row != renderer && row != screen_defaults; }  // how the picture gets to the screen is not the game's
int squad_step() { return settings().squad <= 0 ? 0 : settings().squad < 20 ? 1 : 2; }
int turn_step() { return static_cast<int>(std::lower_bound(kTurnSpeeds, kTurnSpeeds + kTurnSteps - 1, settings().turn_speed) - kTurnSpeeds); }
int scale() { return static_cast<int>(video_scale()); }

namespace {
int *effect(Settings &s, int row) {
    switch (row) {
    case fx_shadows: return &s.shadows;
    case fx_reach: return &s.shadow_reach;
    case fx_shade: return &s.shade;
    case fx_light: return &s.light;
    case fx_surfaces: return &s.surfaces;
    case fx_glow: return &s.glow;
    case fx_sunbeams: return &s.sunbeams;
    case fx_lens: return &s.lens;
    case fx_colors: return &s.colors;
    case fx_edges: return &s.edges;
    default: return nullptr;
    }
}
// EFFECTS sets all of them: off, low, medium, high. In the order of the rows. All but DEPTH OF FIELD: a blurred distance is a matter of taste, so that
// one is only ever switched on by itself (off it goes with the others)
constexpr int kSets[kLevels + 1][fx_edges - fx_shadows + 1] = {{0, 2, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 2, 1, 1, 1, 1, 0, 0, 1, 1}, {2, 2, 2, 2, 2, 1, 1, 0, 1, 2}, {3, 3, 3, 2, 2, 1, 1, 0, 1, 3}};
int set_of(Settings s) {  // -1: a mix of one's own
    for (int k = 0; k <= kLevels; ++k) {
        bool same = true;
        for (int r = fx_shadows; r <= fx_edges; ++r) same = same && (*effect(s, r) == kSets[k][r - fx_shadows] || (r == fx_lens && k));
        if (same) return k;
    }
    return -1;
}
void set_fps(int step) { ps2::between::set(step <= 0 ? 0 : kFps[std::min(step, kFpsSteps)] / kFps[0]); }
void put_set(Settings &s, int k) {
    for (int r = fx_shadows; r <= fx_edges; ++r)
        if (r != fx_lens || !k) *effect(s, r) = kSets[k][r - fx_shadows];
}
}
// SMOOTH EDGES of 1.2 was on: the step of ANTI-ALIASING that leaves EFFECTS where it stood, or the one that looks the same
int smooth_edges_were(Settings s) {
    for (int k = 1; k <= kLevels; ++k)
        if (s.edges = kSets[k][fx_edges - fx_shadows]; set_of(s) == k) return s.edges;
    return 2;
}
bool fx_switch(int row) { return row == fx_sunbeams; }
int fx_level(int row) {
    Settings s = settings();
    if (row != effects) return *effect(s, row);
    const int k = set_of(s);
    if (k >= 0) return k;
    bool others = false;
    for (int r = fx_shadows; r <= fx_edges; ++r) others = others || (r != fx_lens && r != fx_reach && *effect(s, r));
    if (!others) return 0;  // nothing but DEPTH OF FIELD, which is not one of the set
    int least = 1;  // a mix: the set it has at least as much as, but never off
    for (int n = 1; n <= kLevels; ++n) {
        bool all = true;
        for (int r = fx_shadows; r <= fx_edges; ++r) all = all && *effect(s, r) >= kSets[n][r - fx_shadows];
        if (all) least = n;
    }
    return least;
}
std::string effects_text() {
    Settings s = settings();
    std::string text = "effects ";
    const int k = set_of(s);
    if (k >= 0) return text + (k == 0 ? "off" : k == 1 ? "low" : k == 2 ? "medium" : "high") + (s.lens ? ", depth of field " + std::to_string(s.lens) : "");
    for (int r = fx_shadows; r <= fx_edges; ++r) text += std::to_string(*effect(s, r));
    return text;
}

void save() {
    const Settings &s = chosen();
    std::fprintf(stderr, "[graphics] %sview distance %d, troop distance %d, soldiers %d, squad size %d, mass battles %s, CPU power %d, resolution %d, %s, field of view %d, camera height %d, sounds at once %d, sound distance %d, texture filter %u, detail distance %d, animation detail %d, scenery detail %d\n",
                 s.original ? "DW4_ORIGINAL: none of these counts: " : "", s.level_view, s.troop_view, s.troops, s.squad, s.crowded ? "on" : "off", s.power, scale(), widescreen_wanted() ? "16:9" : "4:3", s.fov, s.height, s.sounds, s.reach, filter_places(s.filter), s.detail, s.animation, s.objects);
    std::fprintf(stderr, "[graphics] %s, FPS unlock %s\n", effects_text().c_str(), s.fps > 0 ? std::to_string(kFps[std::min(s.fps, kFpsSteps)]).c_str() : "off");
    if (g_file.empty()) return;
    std::FILE *f = os::open(g_file, "w");
    if (!f) {
        std::fprintf(stderr, "[graphics] cannot write %s\n", g_file.c_str());
        return;
    }
    std::fprintf(f, "# What the GRAPHICS page of the Option menu holds. The game writes this file when a page is left; the resolution and 16:9 are in keys.ini.\n"
                    "view_distance = %d\n# 1: fog, land and people go by how far they are from you, so turning the camera changes nothing about them. 0: by the camera, as in the original.\nsteady_fog = %d\ntroop_distance = %d\nsoldiers = %d\nfield_of_view = %d\n# How far the camera behind the player is raised, 0 to 3.\ncamera_height = %d\n# The right stick turns the camera: 0 never, as in the original, 1 it does, 2 the same with up and down the other way round.\nturn_camera = %d\n# How fast it does, in percent: 50, 75, 100, 150, 200 or 300.\nturn_speed = %d\n# 1: guarding (L1) brings the camera behind the player also while running.\ncenter_camera = %d\n# 1: L1 does that in the middle of an attack.\nattack_centering = %d\ncpu_power = %d\n"
                    "# How textures are read: 0 as in the original, 1 trilinear, 2, 4, 8 or 16 for anisotropic filtering.\ntexture_filter = %u\n"
                    "# Up to where soldiers are drawn in full detail: 1 the usual distance, 2, 3 or 4 times that, 5 everywhere.\ndetail_distance = %d\n"
                    "# How often the steps of soldiers far away are drawn anew: 0 the usual, 1 medium, 2 low, 3 lowest (faster), 4 in every picture (slower).\nanimation_detail = %d\n"
                    "# Houses, fences and trees far away have a simpler model: 0 as in the original, 1 the change to it is a soft one, 2, 3 or 4 also that many times as far away, 5 never.\nscenery_detail = %d\n"
                    "# From the SETTINGS page: people in a squad (0: 4 to 6 as in the original), and whether every squad joins the fight at once.\nsquad_size = %d\nmass_battles = %d\n"
                    "# 0: the stick turns you while you attack, as in Empires. 1: attacks turn to the enemy, as in the original Xtreme Legends.\nturn_lock = %d\n"
                    "# 1: the better known officers have weapons and moves that suit them. 0: plain ones, as in the original.\nunique_officers = %d\n"
                    "# With the disc of Samurai Warriors Xtreme Legends. 1: its 19 characters have a row of their own on the character select screen of Xtreme Legends, and in Empires they are officers of the campaign and stand on the select page of its VS MODE. 0: they are not there.\nsamurai = %d\n"
                    "# 1: a scene of the story with one of them in it, in which he has no voice, goes by at once as if START was pressed. 0: it is played.\nskip_silent_scenes = %d\n"
                    "# Your horse comes when you call it, and held down the button also puts you on it: 1 with L3, 2 with up on the D-pad (which then no longer walks), 0 never, as in the original.\nhorse_whistle = %d\n"
                    "# 1: the names and life bars over people near you are always shown. 2: only those of officers, captains and messengers are. 0: they come and go, as in the original.\nnames_and_life = %d\n"
                    "# 1: soldiers of your side have life bars like the enemy's.\nally_bars = %d\n"
                    "# 1: names and life bars over people far away get smaller with the distance. 0: all have one size, as in the original.\nbars_by_distance = %d\n"
                    "# 1: the morale of an enemy beside his name at the top as in Dynasty Warriors 2, in one row with a line that fills up to the next star.\nmorale_row = %d\n"
                    "# 1: how many pictures a second are shown, and how long the slowest of them took, stands at the top of the picture.\nfps_display = %d\n"
                    "# Xtreme Legends only, a switch of the launcher. 1: you begin with nine characters and earn the others in Musou Mode, as in Dynasty Warriors 4. 0: everybody is there.\nlocked_characters = %d\n"
                    "# Life bars over heads: 0 as in the original, 1 one for a squad with a block for everybody who is left, 2 like those of Dynasty Warriors 2.\nhealth_bars = %d\n"
                    "# 1: the battle stands still for a moment when a player begins a Musou attack, as in the original. 0: it goes on.\nmusou_pause = %d\n"
                    "# 1: filling the Musou gauge by hand, from half or less, gives 30 seconds of a random bonus and some life.\ncharge_reward = %d\n"
                    "# 1: computer officers parry, and finish the strings of blows they begin.\nsmarter_cpu = %d\n"
                    "# 1: mistakes of the original in some attacks are corrected.\nbattle_fixes = %d\n"
                    "# Xtreme Legends only. 1: a scene follows when a well-known enemy officer falls, as in the original. 0: the battle goes on; other scenes stay.\ndefeat_scenes = %d\n"
                    "# When two officers clash, their weapons locked. 1: a bar shows who is winning. 1: the camera goes around them, as in Dynasty Warriors 3. 1: whoever wins throws the enemies around them back.\nclash_bar = %d\nclash_camera = %d\nclash_shockwave = %d\n"
                    "# 1: black bars above and below the scenes of the story, as in the original. 0: the picture goes on there.\nscene_bars = %d\n"
                    "# 1: a player does not get through the gates that reinforcements come from, as in the original. 0: he does, on foot and on a horse.\ngate_walls = %d\n"
                    "# Xtreme Legends only. 1: weapons with bonuses are found in battle, and everybody can use all of them; they no longer grow with experience.\nweapon_loot = %d\n"
                    "# 1: the 10th and 11th weapons are found like the others, on hard maps. 0: by the conditions of the original.\nrare_weapon_loot = %d\n"
                    "# 1: in Free Mode you choose how hard the map is.\nstage_difficulty = %d\n"
                    "# 1: a force of several squads that grows with your rank, in place of the bodyguards.\nbodyguard_force = %d\n"
                    "# The same in Empires, where nobody has bodyguards: the squads come on top of the army.\nempires_bodyguards = %d\n"
                    "# From the SOUND page: how many times the original's sounds may play at once.\nsounds_at_once = %d\n"
                    "# And from how many times as far away they are heard, 1 to 4.\nsound_distance = %d\n"
                    "# The second GRAPHICS page, 0 is as in the original: 0 to 3, sunbeams 0 or 1.\nshadows = %d\nshadow_distance = %d\nambient_occlusion = %d\nlighting = %d\nsurfaces = %d\nglow = %d\ncolors = %d\nsunbeams = %d\ndepth_of_field = %d\nanti_aliasing = %d\n"
                    "# What draws, from the next start on: 0 Direct3D 12, 1 Vulkan. When it cannot start the other one does.\nvulkan = %d\n"
                    "# 1: every picture waits for the screen, even and without tearing. 0: it is shown at once.\nvsync = %d\n"
                    "# More than 60 pictures a second, at the same speed of the game: 0 off as in the original, or how many at most: 120, 180, 240, 480.\nfps_unlock = %d\n"
                    "# 1: a computer that cannot draw every picture in time leaves some out, and the game keeps its speed. 0: the game goes slower.\nframe_skip = %d\n"
                    "# How a picture smaller than the screen is enlarged: 0 plainly, 1 with AMD FSR.\nupscaling = %d\n"
                    "# 1: the game fills the whole screen (F11 switches too). 2: exclusive, the screen itself is set for the game.\nfull_screen = %d\n"
                    "# To what 2 sets it: size, and pictures a second. 0: the desktop's size, and the best rate for 60 pictures a second (60, 120, 240).\nexclusive_width = %d\nexclusive_height = %d\nexclusive_hertz = %d\n"
                    "# 1: the games show the buttons of an Xbox controller.\nxbox_buttons = %d\n",
                 s.level_view, s.steady_fog ? 1 : 0, s.troop_view, s.troops, s.fov, s.height, s.turn, s.turn_speed, s.center ? 1 : 0, s.center_attack ? 1 : 0, s.power, filter_places(s.filter), s.detail, s.animation, s.objects, s.squad, s.crowded ? 1 : 0, s.turn_lock ? 1 : 0, s.unique ? 1 : 0, s.samurai ? 1 : 0, s.skip_silent ? 1 : 0, s.whistle, s.names, s.ally_bars ? 1 : 0, s.bars_by_distance ? 1 : 0, s.morale_row ? 1 : 0, s.fps_shown ? 1 : 0, s.locked ? 1 : 0, s.bars, s.musou_pause ? 1 : 0, s.charge_reward ? 1 : 0, s.smart_cpu ? 1 : 0, s.fixes ? 1 : 0, s.defeat_scenes ? 1 : 0, s.clash_bar ? 1 : 0, s.clash_camera ? 1 : 0, s.clash_wave ? 1 : 0, s.scene_bars ? 1 : 0, s.gate_walls ? 1 : 0, s.loot ? 1 : 0, s.rare_loot ? 1 : 0, s.stage_choice ? 1 : 0, s.force ? 1 : 0, s.empires_force ? 1 : 0, s.sounds, s.reach, s.shadows, s.shadow_reach, s.shade, s.light, s.surfaces, s.glow, s.colors, s.sunbeams, s.lens, s.edges, s.vulkan ? 1 : 0, s.vsync ? 1 : 0, s.fps > 0 ? kFps[std::min(s.fps, kFpsSteps)] : 0, s.frame_skip ? 1 : 0, s.upscaling, full_screen::mode(s.full), full_screen::width.load(), full_screen::height.load(), full_screen::hertz.load(), s.xbox ? 1 : 0);
    std::fclose(f);
}

static std::string times(int n) { return n <= 1 ? std::string("As far as in the original.") : std::to_string(n) + " times the original."; }

static std::string about(int row);
std::string description(int row) {
    if (!off(row)) return about(row);
    if (!settings_held()) return about(row).substr(0, about(row).find('\n')) + (row == turn_speed ? "\nNeeds TURN CAMERA." : "\nNeeds SHADOWS.");  // grey because of another row, not because of a test
    return resets(row) ? std::string("A test: the original game.") : about(row).substr(0, about(row).find('\n')) + "\nOff in this test.";
}
static std::string about(int row) {
    const Settings &s = settings();
    const auto level = [row](const char *low, const char *medium, const char *high) {
        const int l = fx_level(row);
        return std::string("\n") + (l <= 0 ? "Off, as in the original." : l == 1 ? low : l == 2 ? medium : high);
    };
    switch (row) {
    case effects: return "All below but depth of field.\n" + (set_of(s) < 0 ? std::string("Your own mix.") : level("Low.", "Medium.", "High.").substr(1));
    case fx_shadows: return "Real shadows, from the sun." + level("Low.", "Medium: finer.", "High: finest.");
    case fx_reach: return std::string("How far away shadows reach.\n") + (s.shadow_reach >= 3 ? "High: very far." : s.shadow_reach == 2 ? "Medium." : "Low: only near you.");
    case fx_shade: return "Soft shade in the corners." + level("Low.", "Medium.", "High.");
    case fx_light: return "Sun and sky on people and land." + level("Low.", "Medium.", "High.");
    case fx_surfaces: return "Cloth, metal, stone and grass." + level("A little structure.", "More structure.", "Rough.");
    case fx_glow: return "Fire and bright things glow." + level("Low.", "Medium.", "High.");
    case fx_sunbeams: return std::string("Sunlight in the air.\n") + (s.sunbeams ? "On." : "Off, as in the original.");
    case fx_lens: return "A soft, blurred distance." + level("Low: only far away.", "Medium.", "High: strong, and nearer.");
    case fx_colors: return "The colors of the picture." + level("Natural.", "Vivid.", "Like a film.");
    case fx_edges: return "No more jagged edges." + level("Low.", "Medium: exact outlines too.", "High: finest.");
    case fps_unlock:
        return s.fps <= 0 ? std::string("60 pictures a second,\nas in the original.")
                          : std::string("Everything moves smoother.\n") + (s.fps >= kFpsSteps ? "As many pictures as possible." : "Up to " + std::to_string(kFps[s.fps]) + " pictures a second.");
    case full_view: 
        switch (full_screen::mode(s.full)) {
        case full_screen::kWindow: return "The game is in a window.\nF11 switches this as well.";
        case full_screen::kFull: return "Borderless full screen.\nF11 switches this as well.";
        default: break;
        }
        if (screens::is_open()) return s.xbox ? "Up and down: choose.\nA: take it.  Y: back." : "Up and down: choose.\nX: take it.  Triangle: back.";
        return (full_screen::now == full_screen::kExclusive ? screens::said({full_screen::set_width, full_screen::set_height, full_screen::set_hertz}) + "." : std::string("The screen is set for the game.")) +
               (screens::can_open() ? s.xbox ? "\nA: other resolutions." : "\nX: other resolutions." : "");
    case frame_skip: return s.frame_skip ? "A slow PC skips pictures\nand keeps the full speed." : "On a slow PC\nthe game itself gets slower.";
    case vsync: return s.vsync ? "Pictures wait for your screen.\nEven and without tearing." : "Pictures are shown at once.\nFaster controls, but it may tear.";
    case renderer: {
        const auto called = [](bool vulkan) { return std::string(vulkan ? "Vulkan" : "Direct3D 12"); };
        const bool runs = graphics_api() == 1;
        return s.vulkan == runs ? called(runs) + " draws the game.\nIf it runs badly: try " + (runs ? "DirectX." : "Vulkan.") : called(s.vulkan) + ", from the next start.\nNow it is still " + called(runs) + ".";
    }
    case upscaling: return "Enlarging a smaller picture.\n" + std::string(s.upscaling <= 0 ? "The plain way." : "AMD FSR: sharper edges.");
    case buttons: return "The buttons the game shows.\n" + std::string(s.xbox ? "Those of an Xbox controller." : "As in the original.");
    case fx_defaults: return "All effects off, as in the original.";
    case level_view: return "How far you can see.\n" + times(s.level_view);
    case troop_view: return "How far away soldiers appear.\n" + times(s.troop_view);
    case soldiers: return "Soldiers on screen at once.\n" + (s.troops <= 24 ? std::string("Up to 24, the original number.") : "Up to " + std::to_string(s.troops) + ", originally 24.");
    case squad_size: return "Soldiers in each squad.\n" + (s.squad <= 0 ? std::string("4 to 6, as in the original.") : std::to_string(s.squad) + ", originally 4 to 6.");
    case mass_battles: return off(row) ? "All squads fight at once." : s.crowded ? "Every squad joins\nthe fight at once." : "Squads wait behind the front\nline, as in the original.";
    case unique_officers: return s.unique ? "Well known officers fight with\nweapons that suit them." : "Officers fight with plain\nweapons, as in the original.";
    case horse_whistle: {
        if (!s.whistle) return "Your horse stays where it is,\nas in the original.";
        return std::string(s.whistle == 2 ? "D-pad up" : s.xbox ? "L3 (press LS)" : "L3") + " calls your horse.\nHold it to get on, too.";
    }
    case bars_by_distance: return s.bars_by_distance ? "Names and life bars far away\nget smaller, as people do." : "Names and life bars have one\nsize, as in the original.";
    case ally_bars: return s.ally_bars ? "Soldiers of your side have\nlife bars too." : "No life bars over soldiers of\nyour side, as in the original.";
    case fps_display: return s.fps_shown ? "Pictures a second, and how long\nthe slowest of them took." : "How many pictures a second\nare shown: not shown.";
    case enemy_morale: return s.morale_row ? "An enemy's morale in one row,\nas in Dynasty Warriors 2." : "The stars beside an enemy's\nname as in the original.";
    case health_bars: return s.bars == 2 ? "Slim life bars, as in\nDynasty Warriors 2." : s.bars ? "One life bar for each squad,\nand how many of it are left." : "Life bars as in the original.";
    case names_and_life: return s.names == 2 ? std::string("Always for officers, captains\nand messengers. Others: ") + (s.xbox ? "LT." : "L2.") : s.names ? "Names and life of people\nnear you are always shown." : "Names and life come and go,\nas in the original.";
    case musou_pause: return s.musou_pause ? "The battle stops, the camera\nturns as you begin a Musou." : "No stop and no camera turn,\nalso for the True Musou.";
    case charge_reward: return s.charge_reward ? "Fill the Musou gauge by hand\nfor a bonus and some life." : "Filling the Musou gauge gives\nno more, as in the original.";
    case smarter_cpu: return s.smart_cpu ? "Officers parry you and finish\ntheir combos." : "Officers fight\nas in the original.";
    case defeat_scenes: return s.defeat_scenes ? "A scene when an officer\nfalls, as in the original." : "The battle goes on when an\nofficer falls.";
    case clash_bar: return s.clash_bar ? "A bar shows who is winning\nwhen weapons lock." : "Nothing shows who is winning\na clash, as in the original.";
    case clash_camera: return s.clash_camera ? "The camera circles a clash,\nas in Dynasty Warriors 3." : "The camera stays behind you\nin a clash, as in the original.";
    case clash_shockwave: return s.clash_wave ? "The winner of a clash throws\nback the enemies around." : "Winning a clash pushes only\nthe loser, as in the original.";
    case scene_bars: return s.scene_bars ? "Story scenes have black bars,\nas in the original." : "Story scenes fill\nthe whole picture.";
    case gate_walls: return s.gate_walls ? "The gates of reinforcements\nhold you, as in the original." : "You can go through the gates\nreinforcements come from.";
    case skip_silent_scenes: return s.skip_silent ? "Scenes go by when a Samurai\nin them has no voice." : "Every scene is played.\nSTART skips it.";
    case to_misc: return std::string("Gates, horse, Musou, clashes\nand more. ") + (s.xbox ? "A" : "X") + " opens it.";
    case misc_defaults: case samurai_defaults: return "Sets this page back\nto its defaults.";
    case battle_fixes: return s.fixes ? "Mistakes in some attacks\nare corrected." : "Attacks with their mistakes,\nas in the original.";
    case weapon_loot: return s.loot ? "Officers drop weapons that\nanybody can use." : "Weapons grow with experience,\nas in the original.";
    case rare_weapon_loot: return s.rare_loot ? "10th and 11th weapons drop\non hard stages." : "10th and 11th weapons are won\nas in the original.";
    case stage_difficulty: return s.stage_choice ? "Choose how hard a stage is\nin Free Mode." : "Every stage is as hard\nas in the original.";
    case bodyguard_force:
        if (running() == Game::Empires) return s.empires_force ? "Squads of your own follow you.\nChoose them before a battle." : "Your army alone,\nas in the original.";
        return s.force ? "You lead a force of squads\nthat grows with your rank." : "One squad of bodyguards,\nas in the original.";
    case sound_distance: return "From how far away you hear.\n" + times(s.reach);
    case turn_lock: return s.turn_lock ? "Attacks turn to the enemy,\nas in the original." : "Attacks go where you steer,\nas in Empires.";
    case resolution: return "Sharpness of the picture.\n" + picture_size(scale()) + (scale() <= 1 ? ", the original." : ".");
    case texture_filter: return "Clear ground in the distance.\n" + (s.filter <= 0 ? std::string("As in the original.") : s.filter == 1 ? "Trilinear: smooth." : "Anisotropic, " + std::to_string(filter_places(s.filter)) + "x.");
    case steady_fog: return s.steady_fog ? "Turning the camera changes\nneither fog nor who is drawn." : "Fog and soldiers go by the\ncamera, as in the original.";
    case animation_detail: {
        static constexpr const char *kSaid[] = {"Least smooth. Simpler weapons.", "Less smooth. Simpler weapons.", "A bit less. Simpler weapons.", "As usual.", "As smooth as can be. Slower."};
        return std::string("Movement of distant soldiers.\n") + kSaid[animation_step()];
    }
    case detail_distance:
        return "How far soldiers keep full detail.\n" + (s.troops <= 24 && s.troop_view <= 1 ? std::string("All of them, as in the original.") : s.detail >= 5 ? "All of them, however far." : s.detail <= 1 ? "Farther away they are simpler." : std::to_string(s.detail) + " times the usual distance.");
    case scenery_detail:
        return "Houses and trees far away.\n" + (s.objects <= 0 ? std::string("As in the original.") : s.objects == 1 ? "They lose detail softly." : s.objects >= 5 ? "Full detail, however far." : "Full detail " + std::to_string(s.objects) + " times as far.");
    case aspect: return wide() ? "Shape of the picture.\nWide: you see more at the sides." : "Shape of the picture.\nAs in the original.";
    case field_of_view: return "How wide the view is in battle.\n" + (s.fov <= kFov ? std::string("45 degrees, as in the original.") : std::to_string(s.fov) + " degrees, originally 45.");
    case camera_height: return "How high the camera is in battle.\n" + (s.height <= 0 ? std::string("As in the original.") : s.height == 1 ? "A little higher." : s.height == 2 ? "Higher." : "Highest.");
    case turn_camera: return s.turn == 2 ? "The right stick turns the camera,\ninverted: up looks down." : s.turn ? "The right stick turns the camera\naround you, up and down too." : "The right stick does nothing,\nas in the original.";
    case turn_speed: {
        static constexpr const char *kSaid[] = {"Half the normal speed.", "A little slower.", "Normal.", "1.5 times the normal speed.", "Twice the normal speed.", "3 times the normal speed."};
        return std::string("How fast the camera turns.\n") + kSaid[turn_step()];
    }
    case to_camera: return "Field of view, height,\nand turning the camera.";
    case to_detail: return "How far you see, how many\nsoldiers, and how detailed.";
    case to_effects: return "Shadows, lighting, glow\nand other effects.";
    case to_system: return "Resolution, full screen,\nframe rate and buttons.";
    case center_camera: return std::string(s.xbox ? "LB" : "L1") + " puts the camera behind you.\n" + (s.center ? "While you run, too." : "Original: not while you run.");
    case attack_centering: return std::string(s.xbox ? "LB" : "L1") + " while you attack " + (s.center_attack ? "brings\nthe camera behind you." : "leaves\nthe camera, as in the original.");
    case cpu_power: return "How much of your PC is used.\n" + (s.power <= 1 ? std::string("As in the original.") : s.power >= 4 ? std::string("As much as the game needs.") : std::to_string(s.power) + " times the original.");
    default: return "Sets this page\nas in the original game.";
    }
}

bool switched_on(int row) {
    const Settings &s = settings();
    switch (row) {
    case mass_battles: return s.crowded;
    case turn_lock: return s.turn_lock;
    case unique_officers: return s.unique;
    case names_and_life: return s.names;
    case ally_bars: return s.ally_bars;
    case bars_by_distance: return s.bars_by_distance;
    case steady_fog: return s.steady_fog;
    case fps_display: return s.fps_shown;
    case enemy_morale: return s.morale_row;
    case health_bars: return s.bars != 0;
    case musou_pause: return s.musou_pause;
    case charge_reward: return s.charge_reward;
    case smarter_cpu: return s.smart_cpu;
    case battle_fixes: return s.fixes;
    case defeat_scenes: return s.defeat_scenes;
    case clash_bar: return s.clash_bar;
    case clash_camera: return s.clash_camera;
    case clash_shockwave: return s.clash_wave;
    case scene_bars: return s.scene_bars;
    case gate_walls: return s.gate_walls;
    case skip_silent_scenes: return s.skip_silent;
    case weapon_loot: return s.loot;
    case rare_weapon_loot: return s.rare_loot;
    case stage_difficulty: return s.stage_choice;
    case bodyguard_force: return running() == Game::Empires ? s.empires_force : s.force;
    default: return false;
    }
}

// DW4_TEXTS=1, for tests: every description at every value, measured in the font of the running game. The box holds two lines of `most`; what is broken
// where the text itself does not say so is told as well.
void measure_descriptions(const std::function<int(const std::string &)> &width, int most) {
    static const bool wanted = std::getenv("DW4_TEXTS") != nullptr;
    static bool done = false;
    if (!wanted || std::exchange(done, true)) return;
    const Settings before = chosen();
    std::set<std::string> seen;
    int bad = 0;
    const auto look = [&](int row) {
        const std::string all = description(row);
        if (!seen.insert(all).second) return;
        int lines = 0, widest = 0;
        for (std::size_t at = 0; at <= all.size(); ++lines) {
            const std::size_t end = std::min(all.find('\n', at), all.size());
            widest = std::max(widest, width(all.substr(at, end - at))), at = end + 1;
        }
        const bool fits = lines <= 2 && widest <= most;
        bad += !fits;
        std::string shown = all;
        std::replace(shown.begin(), shown.end(), '\n', '|');
        std::fprintf(stderr, "[texts] %s row %d, %d lines, %d of %d: %s\n", fits ? "fits" : "TOO LONG", row, lines, widest, most, shown.c_str());
    };
    for (int row = 0; row <= last_row; ++row)
        for (int n = 0; n < 0x20; ++n) {
            Settings &s = chosen();
            s = before, s.original = n & 0x10, s.xbox = n & 8;
            const int v = n & 7;
            if (int *e = effect(s, row)) *e = v & 3;
            for (int *k : {&s.level_view, &s.troop_view, &s.detail}) *k = std::clamp(v, 1, 5);
            s.power = std::clamp(v, 1, 4), s.height = v & 3, s.objects = std::min(v, 5), s.filter = std::min(v, kFilters), s.squad = kSquads[v % 3], s.upscaling = v & 1;
            s.fov = v ? std::min(kFov + (v - 1) * kFovStep, kFovMost) : kFovMost;
            s.whistle = s.turn = v % 3, s.fps = v % (kFpsSteps + 1), s.turn_speed = kTurnSpeeds[v % kTurnSteps];
            if (row == turn_speed) s.turn = 1;
            s.clash_bar = s.clash_camera = s.clash_wave = s.scene_bars = s.gate_walls = s.defeat_scenes = s.morale_row = s.skip_silent = s.steady_fog = s.bars_by_distance = v & 1, s.animation = kAnimation[v % kAnimations];
            s.center = s.center_attack = s.crowded = s.turn_lock = s.unique = s.names = s.ally_bars = s.musou_pause = s.charge_reward = s.smart_cpu = s.fixes = s.loot = s.rare_loot = s.stage_choice = s.force = s.vsync = s.frame_skip = s.vulkan = s.full = v & 1, s.bars = 0;
            if (row == effects && v < 4) put_set(s, v);
            if (row == soldiers) for (const int t : kTroops) s.troops = t, look(row);
            if (row == detail_distance) s.troops = v == 0 ? 24 : 384;
            look(row);
        }
    chosen() = before;
    std::fprintf(stderr, "[texts] %d descriptions, %d too long\n", static_cast<int>(seen.size()), bad);
}

bool change(int row, int step) {
    if (off(row)) return false;
    Settings &s = chosen();
    const Settings before = s;
    const int before_scale = scale();
    const bool was = larger(s), was_heavier = heavier(s), was_wide = wide();
    switch (row) {
    case level_view: s.level_view = std::clamp(s.level_view + step, 1, 5); break;
    case troop_view: s.troop_view = std::clamp(s.troop_view + step, 1, 5); break;
    case soldiers: s.troops = kTroops[std::clamp(troop_step() + step, 0, static_cast<int>(std::size(kTroops)) - 1)]; break;
    case squad_size: s.squad = kSquads[(squad_step() + step + 3) % 3]; break;
    case mass_battles: s.crowded = !s.crowded; break;
    case turn_lock: s.turn_lock = !s.turn_lock; break;
    case unique_officers: s.unique = !s.unique; break;
    case names_and_life: s.names = (s.names + step + 3) % 3; break;
    case ally_bars: s.ally_bars = !s.ally_bars; break;
    case bars_by_distance: s.bars_by_distance = !s.bars_by_distance; break;
    case steady_fog: s.steady_fog = !s.steady_fog; break;
    case animation_detail: s.animation = kAnimation[std::clamp(animation_step() + step, 0, kAnimations - 1)]; break;
    case fps_display: s.fps_shown = !s.fps_shown; break;
    case enemy_morale: s.morale_row = !s.morale_row; break;
    case health_bars: s.bars = (s.bars + step + 3) % 3; break;
    case musou_pause: s.musou_pause = !s.musou_pause; break;
    case charge_reward: s.charge_reward = !s.charge_reward; break;
    case smarter_cpu: s.smart_cpu = !s.smart_cpu; break;
    case battle_fixes: s.fixes = !s.fixes; break;
    case defeat_scenes: s.defeat_scenes = !s.defeat_scenes; break;
    case clash_bar: s.clash_bar = !s.clash_bar; break;
    case clash_camera: s.clash_camera = !s.clash_camera; break;
    case clash_shockwave: s.clash_wave = !s.clash_wave; break;
    case scene_bars: s.scene_bars = !s.scene_bars; break;
    case gate_walls: s.gate_walls = !s.gate_walls; break;
    case skip_silent_scenes: s.skip_silent = !s.skip_silent; break;
    case weapon_loot: s.loot = !s.loot; break;
    case rare_weapon_loot: s.rare_loot = !s.rare_loot; break;
    case stage_difficulty: s.stage_choice = !s.stage_choice; break;
    case bodyguard_force: (running() == Game::Empires ? s.empires_force : s.force) ^= true; break;
    case horse_whistle: s.whistle = (s.whistle + step + 3) % 3; break;
    case resolution: set_video_scale(static_cast<std::uint32_t>(std::clamp(scale() + step, 1, 4))); break;
    case texture_filter: s.filter = std::clamp(s.filter + step, 0, kFilters); break;
    case detail_distance: s.detail = std::clamp(s.detail + step, 1, 5); break;
    case scenery_detail: s.objects = std::clamp(s.objects + step, 0, 5); break;
    case aspect: set_widescreen(!wide()); break;
    case field_of_view: s.fov = std::clamp(s.fov + step * kFovStep, kFov, kFovMost); break;
    case camera_height: s.height = std::clamp(s.height + step, 0, kHeights); break;
    case turn_camera: s.turn = (s.turn + step + 3) % 3; break;
    case turn_speed: s.turn_speed = kTurnSpeeds[std::clamp(turn_step() + step, 0, kTurnSteps - 1)]; break;
    case center_camera: s.center = !s.center; break;
    case attack_centering: s.center_attack = !s.center_attack; break;
    case cpu_power: s.power = std::clamp(s.power + step, 1, 4); break;
    case renderer: s.vulkan = !s.vulkan; break;
    case fps_unlock: s.fps = std::clamp(s.fps + step, 0, kFpsSteps), set_fps(s.fps); break;
    case vsync: s.vsync = !s.vsync, set_vsync(s.vsync); break;
    case full_view: s.full = (full_screen::mode(s.full) + step + 3) % 3, full_screen::set(s.full); break;
    case frame_skip: s.frame_skip = !s.frame_skip, set_frame_skip(s.frame_skip); break;
    case upscaling: s.upscaling = s.upscaling ? 0 : 1, set_upscaling(s.upscaling); break;
    case buttons: s.xbox = !s.xbox; break;
    case sounds_at_once: s.sounds = std::clamp(s.sounds + step, 1, kMostSounds); break;
    case sound_distance: s.reach = std::clamp(s.reach + step, 1, kMostReach); break;
    case effects: put_set(s, std::clamp(set_of(s) < 0 && step > 0 ? fx_level(row) : fx_level(row) + step, 0, kLevels)); break;
    case fx_shadows: case fx_reach: case fx_shade: case fx_light: case fx_surfaces: case fx_glow: case fx_sunbeams: case fx_lens: case fx_colors: case fx_edges: {
        int &level = *effect(s, row);
        level = fx_switch(row) ? !level : std::clamp(level + step, row == fx_reach ? 1 : 0, kLevels);
        break;
    }
    default: break;
    }
    if (!was && larger(s) && s.sounds == 1) s.sounds = kMostSounds;
    if (!was_heavier && heavier(s)) s.power = std::max(s.power, kMorePower);
    return before != s || before_scale != scale() || was_wide != wide();
}

bool set_defaults(int row) {
    if (off(row)) return false;
    Settings &s = chosen();
    const Settings first;
    switch (page_of(row)) {
    case 1: s.fov = first.fov, s.height = first.height, s.turn = first.turn, s.turn_speed = first.turn_speed, s.center = first.center, s.center_attack = first.center_attack, s.scene_bars = first.scene_bars; break;
    case 2: s.level_view = first.level_view, s.troop_view = first.troop_view, s.steady_fog = first.steady_fog, s.troops = first.troops, s.filter = first.filter, s.detail = first.detail, s.animation = first.animation, s.objects = first.objects; break;
    case 3: put_set(s, 0); break;
    case 4:
        s.power = heavier(s) ? kMorePower : first.power, s.fps = first.fps, s.upscaling = first.upscaling, s.vsync = first.vsync, s.frame_skip = first.frame_skip, s.xbox = first.xbox;  // what draws stays: it may be the only one that works
        set_fps(s.fps), set_video_scale(1), set_vsync(s.vsync), set_frame_skip(s.frame_skip), set_upscaling(s.upscaling);
        if (!settings_held()) set_widescreen(false);
        break;
    case kMisc:
        s.gate_walls = first.gate_walls, s.whistle = first.whistle, s.musou_pause = first.musou_pause, s.charge_reward = first.charge_reward, s.fixes = first.fixes;
        s.clash_bar = first.clash_bar, s.clash_camera = first.clash_camera, s.clash_wave = first.clash_wave;
        if (running() == Game::Xl) s.turn_lock = first.turn_lock, s.defeat_scenes = first.defeat_scenes;  // Empires has no such rows
        break;
    case kSamurai: s.skip_silent = first.skip_silent; break;
    default: return false;
    }
    return true;
}
void set_battle_defaults() {
    if (settings_held()) return;
    Settings &s = chosen();
    const Settings first;
    s.squad = first.squad, s.crowded = first.crowded, s.unique = first.unique, s.smart_cpu = first.smart_cpu;  // (MISCELLANEOUS has a DEFAULT of its own)
    s.names = first.names, s.ally_bars = first.ally_bars, s.bars = first.bars, s.bars_by_distance = first.bars_by_distance, s.morale_row = first.morale_row;
    if (running() == Game::Xl) s.loot = first.loot, s.rare_loot = first.rare_loot, s.stage_choice = first.stage_choice, s.force = first.force;  // Empires has no such rows
    else s.empires_force = first.empires_force;
}
void set_sound_defaults() {
    if (!settings_held()) chosen().sounds = Settings{}.sounds, chosen().reach = Settings{}.reach;
}

}  // namespace graphics

namespace {

// ---------------------------------------------------------------- what is where
constexpr std::uint32_t kMenu = 0x05300000, kMenuRoom = 0x100000, kOldMenu = 0x05000000, kMagic = 0x4D344544;  // build_menu.py's block, the moves of the officers behind it; its header:
constexpr std::uint32_t kListPixels = kMenu + 0x08, kTitlePixels = kMenu + 0x0C, kPagePixels = kMenu + 0x10, kPageClut = kMenu + 0x14;
constexpr std::uint32_t kListHeight = kMenu + 0x18, kPageHeight = kMenu + 0x1C, kListEnd = kMenu + 0x20, kEnds = kMenu + 0x100;
constexpr std::uint32_t kEffectsPixels = kMenu + 0x84, kEffectsHeight = kMenu + 0x88;  // the second page: its ten labels, OFF and ON
constexpr std::uint32_t kSettingsPixels = kMenu + 0x8C, kSettingsHeight = kMenu + 0x90;  // our rows of the Settings page, and the words of their choices

constexpr std::uint32_t kDetailPixels = kMenu + 0x9C, kDetailHeight = kMenu + 0xA0;
constexpr std::uint32_t kMiscPixels = kMenu + 0xA4, kMiscHeight = kMenu + 0xA8, kSamuraiEnd = kMenu + 0xAC;        // the pages MISCELLANEOUS and SAMURAI WARRIORS; how wide the name of the latter is in the list
constexpr std::uint32_t kScreenPixels = kMenu + 0x94, kScreenHeight = kMenu + 0x98;      // the third page
constexpr std::uint32_t kOpen = 0x05F00000, kRows = 0x05F00004, kRow = 0x05F00008;  // which page is open; rows of the list; row of the page
constexpr std::uint32_t kGraphicsPage = 1, kSettingsPage = 2;
constexpr std::uint32_t kUploads = 0x05F10000, kPackets = 0x05F20000, kPacketRoom = 0x8000;

constexpr std::uint32_t kWork = 0x363198;                                    // pointer to the Option menu's work area; in it:
constexpr std::uint32_t kTex0 = 0x47A0, kUpload = 0x49A0, kUploadSize = 0x140;  // of each picture: TEX0, and what sends it to video memory
constexpr std::uint32_t kList = 0x4610, kListRow = 0x98FC, kFade = 0x9870;
constexpr std::uint32_t kPressed = 0x362D18, kRepeated = 0x362D1C;  // buttons of player 1

constexpr std::uint32_t kState = 11, kSamuraiState = 9, kScreenAdjust = 3;  // our state numbers in the menu, and the one our rows stand below
constexpr int kLabelRow = 30, kCell = 96, kWideCell = 124, kCellRow = 32, kPageTbp = 0x2580, kWordAtLabel = 132, kMoraleAt = 152, kShortWord = 64;  // from there on EXCLUSIVE stands beside BUTTONS and DEFAULT (AT_LABEL in build_menu.py); kShortWord: how wide DW2 is, which stands behind the cells of NORMAL and LARGE (AT_WORD there)
enum Word { normal, large, huge, no, yes, narrow_picture, wide_picture, fsr, ps2_buttons, xbox_buttons, directx, with_l3 = 5, with_up, invert = 5, by_squad = 5, only_named };  // the words of the choices; with_l3 and with_up are on MISCELLANEOUS, invert on the first page, the last two on the Settings page

using namespace graphics;
using namespace draw;

// where a row of the pages stands: the last one apart
constexpr int label_y(int row) { return resets(row) ? 360 : 86 + (row - first_of(page_of(row))) * (page_of(row) >= 3 ? 22 : 30); }  // the last two are long, and the box with the words begins below them
// The lettering is in six pictures, each made of a list in build_menu.py, whose order this is: the first page, the camera and the SOUND page; the effects; the system; our rows of the SETTINGS page;
// the detail; MISCELLANEOUS
enum Letters { first_page, second_page, third_page, settings_rows, detail_page, misc_page };
constexpr int kReachAt = 84;
const std::vector<int> kSheets[] = {
    {to_camera, to_detail, to_effects, to_system, field_of_view, camera_height, turn_camera, turn_speed, center_camera, attack_centering, camera_defaults, sounds_at_once, sound_distance, scene_bars},
    {effects, fx_shadows, fx_reach, fx_shade, fx_light, fx_surfaces, fx_glow, fx_sunbeams, fx_lens, fx_colors, fx_edges, fx_defaults},
    {resolution, upscaling, aspect, full_view, vsync, fps_unlock, frame_skip, renderer, cpu_power, buttons, screen_defaults},
    {squad_size, mass_battles, unique_officers, smarter_cpu, to_misc, names_and_life, health_bars, ally_bars, bars_by_distance, enemy_morale, weapon_loot, rare_weapon_loot, stage_difficulty, bodyguard_force},
    {level_view, troop_view, steady_fog, soldiers, detail_distance, animation_detail, scenery_detail, texture_filter, detail_defaults},
    {gate_walls, horse_whistle, musou_pause, charge_reward, battle_fixes, clash_bar, clash_camera, clash_shockwave, turn_lock, defeat_scenes, misc_defaults, skip_silent_scenes}};
constexpr int beside(int row) { return row == enemy_morale ? ally_bars : row == fx_reach ? fx_glow : -1; }  // in whose line it stands (BESIDE there)
constexpr Letters kPageSheets[] = {first_page, first_page, detail_page, second_page, third_page, misc_page, misc_page};
int lines_of(Letters sheet) { return static_cast<int>(std::count_if(kSheets[sheet].begin(), kSheets[sheet].end(), [](int r) { return beside(r) < 0; })); }  // the words of the choices are below them
struct Label {
    Letters sheet;
    int number, line;  // among all names, for their widths; in its picture
};
Label label_of(int row) {
    if (row == samurai_defaults) row = misc_defaults;  // the same word, on the same picture
    int number = 0;
    for (int k = 0; k < static_cast<int>(std::size(kSheets)); ++k) {
        int line = 0;
        for (const int r : kSheets[k]) {
            if (r == row) return {static_cast<Letters>(k), number, beside(row) < 0 ? line : label_of(beside(row)).line};
            ++number, line += beside(r) < 0;
        }
    }
    return {first_page, 0, 0};
}
Letters sheet_of(int row) { return label_of(row).sheet; }
draw::Box label_box(int row) {  // where it is in its picture
    const int x = row == enemy_morale ? kMoraleAt : row == fx_reach ? kReachAt : 0;
    const int to = row == ally_bars ? kMoraleAt : row == buttons || row == screen_defaults ? kWordAtLabel : row == fx_glow ? kReachAt : 256;  // MORALE, EXCLUSIVE in grey and in yellow, SHADOW DISTANCE begin there
    return {x, label_of(row).line * kLabelRow, to - x, kLabelRow};
}
std::uint32_t end_of(int row) { return ld32(kEnds + static_cast<std::uint32_t>(label_of(row).number) * 4); }  // and its width

// The Settings page: the game's rows are DIFFICULTY, EVENTS and DEFAULT, ours up to five before the last. We have three pages of them: L1 and R1 change them over
enum SettingsRow { difficulty, events, our_first, our_last = our_first + 4, settings_default };
constexpr int kOurs = our_last - our_first + 1, kOurSets = 3;
constexpr int kOrder[kOurSets][kOurs] = {{squad_size, mass_battles, unique_officers, smarter_cpu, to_misc}, {names_and_life, health_bars, ally_bars, bars_by_distance, enemy_morale}, {weapon_loot, rare_weapon_loot, stage_difficulty, bodyguard_force, -1}};  // -1: not there
int g_our_set = 0;
int g_enters = -1;  // whether the line at the foot of GRAPHICS speaks of Enter or of Change
constexpr int kSettingsRows = 8, kSettingsY[kSettingsRows] = {88, 158, 189, 220, 251, 282, 313, 344}, kChoiceX[3] = {285, 370, 455}, kSquadX[3] = {285, 377, 464};
constexpr std::uint32_t kSettingsRow = 0xB320, kSettingsLabels = 0x630DB8, kSettingsLines = 0x630DC8, kDefaultPlace = 252 + 116, kChoices = 0x630D90;
bool ours(std::uint32_t row) { return row >= our_first && row <= our_last; }
int setting_of(std::uint32_t row) { return kOrder[g_our_set][row - our_first]; }
bool unused(std::uint32_t row) { return ours(row) && setting_of(row) < 0; }
std::uint32_t grey(int row, std::uint32_t alpha) { return off(row) ? alpha * 3 / 10 : alpha; }

// A state saved by an older build brings that build's lettering along, which has other rows: the file's is put back
void renew_lettering() {
    constexpr std::uint32_t kVersion = 36;  // build_menu.py's
    static bool tried = false;
    if (tried || (ld32(kMenu) != kMagic && ld32(kOldMenu) != kMagic) || ld32(kMenu + 4) == kVersion) return;  // (it lay elsewhere up to version 1.2)
    std::FILE *f = os::open(g_options.game_dir + "/menu.bin", "rb");
    std::vector<std::uint8_t> data(kMenuRoom);
    const std::size_t n = f ? std::fread(data.data(), 1, data.size(), f) : 0;
    if (f) std::fclose(f);
    data.resize(n & ~std::size_t{3});
    std::uint32_t version = 0;
    if (data.size() > 8) std::memcpy(&version, data.data() + 4, 4);
    if (version != kVersion) {
        tried = true;
        std::fprintf(stderr, "[graphics] no menu.bin of version %u in %s\n", kVersion, g_options.game_dir.c_str());
        return;
    }
    for (std::size_t i = 0; i < data.size(); i += 4) {
        std::uint32_t v;
        std::memcpy(&v, data.data() + i, 4);
        st32(kMenu + static_cast<std::uint32_t>(i), v);
    }
    std::fprintf(stderr, "[graphics] the loaded state is from an older build: its menu lettering was renewed\n");
}

bool ready() { return ld32(0x6312C0) == 0x6263C0u && ld32(0x62C320) == 0x27BDFF80u && ld32(kMenu) == kMagic; }
bool page() { return ready() && ld32(kOpen) == kGraphicsPage; }
bool settings_page() { return ready() && ld32(kOpen) == kSettingsPage; }
void set(Cpu &c, int reg, std::uint32_t value) { c.r[reg].sd[0] = static_cast<std::int32_t>(value); }

// ---------------------------------------------------------------- drawing
// A copy of one of the menu's upload blocks that sends another picture
std::uint32_t own_upload(int slot, int like, std::uint32_t pixels, std::uint32_t width, std::uint32_t height, bool bytes, std::uint32_t clut = 0, int tbp = -1) {
    const std::uint32_t to = kUploads + slot * kUploadSize, from = ld32(kWork) + kUpload + like * kUploadSize;
    for (std::uint32_t i = 0; i < kUploadSize; i += 8) st64(to + i, ld64(from + i));
    const std::uint32_t quads = width * height / (bytes ? 16u : 32u);
    if (tbp >= 0) st32(to + 0x24, (ld32(to + 0x24) & ~0x3FFFu) | static_cast<std::uint32_t>(tbp));
    st32(to + 0x40, width), st32(to + 0x44, height);
    st32(to + 0x60, (ld32(to + 0x60) & ~0x7FFFu) | quads);
    st32(to + 0x120, pixels), st32(to + 0x124, quads);
    if (clut) st32(to + 0x130, clut);
    return to;
}

std::uint64_t tex0_of(int picture) { return ld64(ld32(kWork) + kTex0 + picture * 8); }

// The line under a row, from one the game made for the row at `from_y`
void underline(Packet &p, std::uint32_t like, int from_y, int y, std::uint32_t alpha) {
    const std::uint32_t to = p.at, move = screen_y(y) - screen_y(from_y);
    for (std::uint32_t i = 0; i < 0x270; i += 8) st64(to + i, ld64(like + i));
    for (std::uint32_t part = 0; part < 3; ++part)
        for (std::uint32_t corner = 0; corner < 4; ++corner) {
            const std::uint32_t at = to + part * 0xD0 + 0x68 + corner * 0x18;
            if (ld8(at + 3)) st8(at + 3, static_cast<std::uint8_t>(alpha));
            st16(at + 0x12, static_cast<std::uint16_t>(ld16(at + 0x12) + move));
        }
    p.at += 0x270;
}

void panel(Packet &p, Box b, std::uint32_t alpha) {
    const std::uint64_t t = tex0_of(8);
    const int xs[] = {b.x, b.x + 8, b.x + b.w - 8, b.x + b.w}, ys[] = {b.y, b.y + 8, b.y + b.h - 8, b.y + b.h}, us[] = {0, 8, 24, 32};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            sprite(p, t, {us[c], us[r], us[c + 1] - us[c], us[r + 1] - us[r]}, {xs[c], ys[r], xs[c + 1] - xs[c], ys[r + 1] - ys[r]}, alpha, 2, r == 1 || c == 1);
}

// The lettering, and the texture it is then
std::uint64_t send_letters(Letters which = first_page) {
    if (which == settings_rows) upload(own_upload(4, 47, ld32(kSettingsPixels), 256, ld32(kSettingsHeight), true, ld32(kPageClut), kPageTbp));
    else if (which == detail_page) upload(own_upload(6, 47, ld32(kDetailPixels), 256, ld32(kDetailHeight), true, ld32(kPageClut), kPageTbp));
    else if (which == misc_page) upload(own_upload(7, 47, ld32(kMiscPixels), 256, ld32(kMiscHeight), true, ld32(kPageClut), kPageTbp));
    else if (which == third_page) upload(own_upload(5, 47, ld32(kScreenPixels), 256, ld32(kScreenHeight), true, ld32(kPageClut), kPageTbp));
    else if (which == second_page) upload(own_upload(3, 47, ld32(kEffectsPixels), 256, ld32(kEffectsHeight), true, ld32(kPageClut), kPageTbp));
    else upload(own_upload(0, 47, ld32(kPagePixels), 256, ld32(kPageHeight), true, ld32(kPageClut), kPageTbp));
    return (tex0_of(47) & ~0x3FFFull) | kPageTbp;
}

// A bar like that of a volume in the row at `y`, step 1 to steps
void bar(Packet &p, int y, int step, int steps, std::uint32_t alpha) {
    const int width = (15 * step + steps / 2) / steps * 14 + 23;
    sprite(p, tex0_of(2), {0, 0, 256, 24}, {294, y + 4, 256, 24}, alpha);
    sprite(p, tex0_of(3), {0, 0, width, 24}, {294, y + 4, width, 24}, alpha, 3);
}

// One of the words of a choice, at the left end of its cell
void word(Packet &p, std::uint64_t letters, int x, int y, Word which, bool chosen, std::uint32_t alpha, Letters sheet = first_page) {
    const int from = lines_of(sheet) * kLabelRow + (sheet == settings_rows ? which : which - no) * kCellRow;
    sprite(p, letters, {chosen ? kCell : 0, from, kCell, kCellRow - 4}, {x, y, kCell, kCellRow - 4}, alpha);  // the last rows of a cell are empty
}
void on_or_off(Packet &p, std::uint64_t letters, int y, bool is_on, std::uint32_t alpha, Letters sheet = first_page) {
    word(p, letters, kChoiceX[0], y, yes, is_on, alpha, sheet), word(p, letters, kChoiceX[1], y, no, !is_on, alpha, sheet);
}
void said(Packet &p, int row, std::uint32_t alpha) {
    const int y = row >= squad_size ? 344 : 332;  // on the Settings page below its last row
    panel(p, {299, y, 314, 54}, alpha);
    measure_descriptions([](const std::string &s) { return std::accumulate(s.begin(), s.end(), 0, [](int w, char ch) { return w + advance(ch); }); }, 298);
    text(p, description(row), 309, y + 6, 298, alpha);
}

void page_number(Packet &p, int page, int of, std::uint32_t alpha) {
    const bool xbox = settings().xbox;  // the letters of its controller are wider
    line(p, (xbox ? "LB / RB:  Page " : "L1 / R1:  Page ") + std::to_string(page + 1) + " of " + std::to_string(of), xbox ? 424 : 444, 36, xbox ? 210 : 190, alpha);
}

void page_name(Packet &p, int page, std::uint32_t alpha) {
    const bool xbox = settings().xbox;
    if (page && page < kMisc) line(p, std::string(xbox ? "LB / RB:  " : "L1 / R1:  ") + kPageNames[page], xbox ? 424 : 444, 36, xbox ? 210 : 190, alpha);
}

void draw_page() {
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade), row = ld32(kRow);
    const std::uint32_t lines = w + 0x9900 + buffer * 0x910 + 0x1C0;  // the line under the first row of the Settings page (label at 88)
    const Settings &s = settings();

    const int which = page_of(static_cast<int>(row)), first = first_of(which), end = first + rows_of(which);
    const Letters sheet = kPageSheets[which];
    if (which == kSamurai) g_samurai_drawn = frame_count();
    const std::uint64_t letters = send_letters(sheet);
    Packet a(kPackets + buffer * kPacketRoom);
    for (int i = first; i < end; ++i)
        sprite(a, letters, label_box(i), {74, label_y(i), label_box(i).w, kLabelRow}, grey(i, alpha));
    for (int i = first; i < end; ++i) underline(a, lines, 88, label_y(i), alpha);
    const auto choice = [&](int r, int place, Word w, bool chosen) { word(a, letters, kChoiceX[place], label_y(r), w, chosen, grey(r, alpha), sheet); };
    if (which == 3) {
        on_or_off(a, letters, label_y(fx_sunbeams), fx_level(fx_sunbeams) != 0, grey(fx_sunbeams, alpha), sheet);
    } else if (which == 4) {
        choice(upscaling, 0, no, !s.upscaling), choice(upscaling, 1, fsr, s.upscaling == 1);
        const bool list = screens::is_open();  // it lies over the choices of the rows below FULL SCREEN
        choice(aspect, 0, narrow_picture, !wide()), choice(aspect, 1, wide_picture, wide());
        if (!list) on_or_off(a, letters, label_y(vsync), s.vsync, alpha, sheet), on_or_off(a, letters, label_y(frame_skip), s.frame_skip, alpha, sheet);
        const int screen = full_screen::mode(s.full);  // OFF, ON and EXCLUSIVE, which stands in a wider cell like the renderers
        choice(full_view, 0, no, !screen), choice(full_view, 1, yes, screen == full_screen::kFull);
        sprite(a, letters, {kWordAtLabel, label_of(screen == full_screen::kExclusive ? screen_defaults : buttons).line * kLabelRow, kWideCell, kCellRow - 4}, {kChoiceX[2] + 4, label_y(full_view), kCell, kCellRow - 4}, alpha);
        if (!list) choice(buttons, 0, ps2_buttons, !s.xbox), choice(buttons, 1, xbox_buttons, s.xbox);
        for (int vulkan = list ? 2 : 0; vulkan < 2; ++vulkan)  // the last two words of that picture, in wider cells
            sprite(a, letters, {s.vulkan == (vulkan != 0) ? kWideCell : 0, lines_of(third_page) * kLabelRow + (directx - no + vulkan) * kCellRow, kWideCell, kCellRow - 4}, {kChoiceX[vulkan] - (vulkan ? -4 : 4), label_y(renderer), kCell, kCellRow - 4}, alpha);
    } else if (which == 2) {
        on_or_off(a, letters, label_y(steady_fog), s.steady_fog, grey(steady_fog, alpha), sheet);
    } else if (which == 1) {
        for (int i = 0; i < 3; ++i) word(a, letters, kSquadX[i], label_y(turn_camera), i == 2 ? no : i ? invert : yes, s.turn == (i + 1) % 3, grey(turn_camera, alpha));
        on_or_off(a, letters, label_y(center_camera), settings().center, grey(center_camera, alpha));
        on_or_off(a, letters, label_y(attack_centering), settings().center_attack, grey(attack_centering, alpha));
        on_or_off(a, letters, label_y(scene_bars), settings().scene_bars, grey(scene_bars, alpha));
    } else if (which >= kMisc) {
        for (int r = first; r < end - 1; ++r)
            if (r != horse_whistle) on_or_off(a, letters, label_y(r), switched_on(r), grey(r, alpha), sheet);
        for (int i = 0; which == kMisc && i < 3; ++i) word(a, letters, kSquadX[i], label_y(horse_whistle), i == 2 ? no : i ? with_up : with_l3, s.whistle == (i + 1) % 3, grey(horse_whistle, alpha), sheet);
    }
    std::uint32_t quads = a.close();
    link(a.start, quads);
    const std::uint32_t done = a.at;

    for (const int picture : {8, 2, 3}) upload(w + kUpload + picture * kUploadSize);
    Packet b((done + 0x3F) & ~0x3Fu);
    const auto bar_of = [&](int r, int step, int steps) { bar(b, label_y(r), step, steps, grey(r, alpha)); };
    if (which == 3) {
        for (int r = effects; r < fx_defaults; ++r)
            if (!fx_switch(r)) bar_of(r, fx_level(r), kLevels);
    } else if (which == 4) {
        bar_of(resolution, scale(), 4);
        if (!screens::is_open()) bar_of(cpu_power, s.power, 4), bar_of(fps_unlock, s.fps + 1, kFpsSteps + 1);
        else {  // the list of resolutions, the chosen one in the middle
            constexpr Box kList{304, 177, 220, 150};
            for (int k = 0; k < 3; ++k) panel(b, kList, alpha);  // one alone lets the lines of the rows through
            for (int i = -screens::kAround; i <= screens::kAround; ++i)
                if (const std::string what = screens::line(i); !what.empty()) line(b, what, kList.x + 14, kList.y + 5 + 20 * (i + screens::kAround), kList.w - 28, i ? alpha * 6 / 10 : alpha, 6, i ? 0x808080 : 0x209090);
        }
    } else if (which == 2) {
        bar_of(level_view, s.level_view, 5), bar_of(troop_view, s.troop_view, 5), bar_of(soldiers, troop_step() + 1, troop_steps());
        bar_of(texture_filter, s.filter + 1, kFilters + 1), bar_of(detail_distance, s.detail, 5), bar_of(animation_detail, animation_step() + 1, kAnimations), bar_of(scenery_detail, s.objects + 1, 6);
    } else if (which == 1) {
        bar_of(field_of_view, fov_step() + 1, fov_steps()), bar_of(camera_height, s.height + 1, kHeights + 1), bar_of(turn_speed, turn_step() + 1, kTurnSteps);
    }
    said(b, static_cast<int>(row), alpha);
    page_name(b, which, alpha);
    quads = b.close();
    link(b.start, quads);
}

// Our rows of the Settings page, and what they say in place of the picture beside the rows
void draw_settings() {
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade), row = ld32(kRow);
    const std::uint32_t lines = w + 0x9900 + buffer * 0x910 + 0x1C0;
    const std::uint64_t letters = send_letters(settings_rows);
    Packet a(kPackets + buffer * kPacketRoom);
    const Settings &s = settings();
    for (std::uint32_t r = our_first; ours(r) && !unused(r); ++r) {
        const int which = setting_of(r), y = kSettingsY[r];
        const auto one_of = [&](int place, Word what, bool is) { word(a, letters, kSquadX[place], y, what, is, grey(which, alpha), settings_rows); };
        const auto like_dw2 = [&](int place, bool is) {
            sprite(a, letters, {2 * kCell, lines_of(settings_rows) * kLabelRow + (is ? large : normal) * kCellRow, kShortWord, kCellRow - 4}, {kSquadX[place] + (kCell - kShortWord) / 2, y, kShortWord, kCellRow - 4}, grey(which, alpha));
        };
        sprite(a, letters, label_box(which), {74, y, label_box(which).w, kLabelRow}, grey(which, alpha));
        underline(a, lines, kSettingsY[0], y, alpha);
        if (which == squad_size) for (int i = 0; i < 3; ++i) one_of(i, static_cast<Word>(normal + i), squad_step() == i);
        else if (which == enemy_morale) one_of(0, normal, !s.morale_row), like_dw2(1, s.morale_row);
        else if (which == health_bars) one_of(0, normal, !s.bars), one_of(1, by_squad, s.bars == 1), like_dw2(2, s.bars == 2);
        else if (which == names_and_life) one_of(0, yes, s.names == 1), one_of(1, only_named, s.names == 2), one_of(2, no, !s.names);
        else if (which != to_misc) on_or_off(a, letters, y, switched_on(which), grey(which, alpha), settings_rows);
    }
    std::uint32_t quads = a.close();
    link(a.start, quads);
    const std::uint32_t done = a.at;
    upload(w + kUpload + 8 * kUploadSize);
    Packet b((done + 0x3F) & ~0x3Fu);
    if (ours(row)) said(b, setting_of(row), alpha);
    page_number(b, g_our_set, kOurSets, alpha);
    quads = b.close();
    link(b.start, quads);
}

}  // namespace

// ---------------------------------------------------------------- the hooks (their addresses are in dw4ce.cpp)
namespace menu {

// The list of the Option menu has just been filled with the states of its rows, 9 at most, and their number behind them
std::uint32_t rows_made(Cpu &) {
    if (!ready()) return 0;
    const std::uint32_t list = ld32(kWork) + kList;
    std::uint32_t n = ld32(list + 0x24), at = 0;
    if (n == 0 || n > 9) return 0;
    while (at < n && ld32(list + at * 4) != kScreenAdjust) ++at;
    if (at == n) return 0;
    for (const std::uint32_t ours : {samurai_section() ? kSamuraiState : 0u, kState}) {
        if (!ours) continue;
        for (std::uint32_t i = n++; i > at + 1; --i) st32(list + i * 4, ld32(list + (i - 1) * 4));
        st32(list + (at + 1) * 4, ours);
    }
    if (n <= 9) st32(list + 0x24, n);  // with ten rows the tenth has this place and `row_count` knows the number. An eleventh lies on the word that says whether ENDINGS is there: it is then, and the word stays true
    st32(kRows, n);
    st32(kOpen, 0);
    return 0;
}

namespace {
void row_count(Cpu &c, int reg) {
    if (ready() && ld32(kRows) > 9) set(c, reg, ld32(kRows));
}
}
std::uint32_t row_count_v0(Cpu &c) { return row_count(c, 2), 0; }
std::uint32_t row_count_a1(Cpu &c) { return row_count(c, 5), 0; }
std::uint32_t row_search(Cpu &c) {
    if (ready() && ld32(kRows) > 9) set(c, 3, c.r[5].sd[0] < static_cast<std::int64_t>(ld32(kRows)));
    return 0;
}

// The labels of the list are about to be sent to video memory: ours have one more. jal 0x1330D0, its delay slot does a1 = v0 + at
std::uint32_t list_labels(Cpu &c) {
    if (ready() && ld32(kRows)) set(c, 1, own_upload(1, 50, ld32(kListPixels), 280, ld32(kListHeight), false) - c.r[2].w[0]);
    return 0;
}

// The list's nine labels are in the drawing list: the tenth and the eleventh, when there are
std::uint32_t list_tenth(Cpu &) {
    if (!ready() || ld32(kRows) < 10) return 0;
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade);
    Packet p(kPackets + buffer * kPacketRoom);
    for (int r = 9; r < static_cast<int>(ld32(kRows)); ++r) {
        sprite(p, tex0_of(50), {0, static_cast<int>(ld32(w + kList + r * 4)) * kLabelRow, 232, kLabelRow}, {74, 88 + r * kLabelRow, 232, kLabelRow}, alpha);
        underline(p, w + 0xEE0 + buffer * 0x1B10 + 0x520 + 8 * 0x270, 88 + 8 * kLabelRow, 88 + r * kLabelRow, alpha);
    }
    const std::uint32_t quads = p.close();
    link(p.start, quads);
    return 0;
}

// The glow behind the chosen row. jal 0x153DA0(packet, x, y, z, width, ...), its delay slot does t0 = v0 + 0x64
std::uint32_t list_glow(Cpu &c) {
    if (!ready() || !ld32(kRows)) return 0;
    const std::uint32_t w = ld32(kWork), row = ld32(w + kListRow);
    if (row >= ld32(kRows)) return 0;
    if (row >= 9) set(c, 6, 88 + row * kLabelRow);
    if (const std::uint32_t state = ld32(w + kList + row * 4); state == kState || state == kSamuraiState) set(c, 2, ld32(state == kState ? kListEnd : kSamuraiEnd) + 7);
    return 0;
}

// A row of the list was chosen, v0 its state: ours is the Settings page, dressed up
std::uint32_t chosen(Cpu &c) {
    if (!ready()) return 0;
    const std::uint32_t state = c.r[2].w[0];
    const bool samurai = state == kSamuraiState, page = state == kState || samurai;
    st32(kOpen, page ? kGraphicsPage : state == 0 ? kSettingsPage : 0);
    if (page) set(c, 2, 0), g_enters = -1;
    if (page || state == 0) {
        st32(kRow, samurai ? static_cast<std::uint32_t>(first_of(kSamurai)) : 0);
        for (const std::uint32_t table : {kSettingsLabels, kSettingsLines}) st32(table + 2 * 4, kDefaultPlace);  // DEFAULT, below our rows
        for (std::uint32_t i = 0; i < 5; ++i) st32(kChoices + i * 4, 115 + i * 85);  // BEGINNER to EXPERT one column to the left: with 200 there was a hole before them
    }
    return 0;
}

// 0x62CFC8: DIFFICULTY's choices are in the list, ON and OFF of EVENTS come next. They take their places from the same table, one place on (s3); two now
std::uint32_t events_places(Cpu &c) {
    if (settings_page() && ld32(kChoices) == 115) set(c, 19, c.r[19].w[0] + 4);
    return 0;
}

// The page's title: jal 0x1330D0 with a1 the block of the titles
std::uint32_t title(Cpu &c) {
    if (page()) set(c, 5, own_upload(2, 47, ld32(kTitlePixels), 240, 624, true));
    return 0;
}

namespace {
std::uint32_t with_sound(Cpu &c, int sound) {
    if (sound < 0) return 0x62C534;
    set(c, 4, static_cast<std::uint32_t>(sound));
    set(c, 31, 0x62C534);
    return 0x19A800;
}
// The Settings page itself: its own rows do what they did, but which row is the next is ours to say
std::uint32_t settings_input(Cpu &c) {
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated);
    std::uint32_t row = ld32(kRow) % kSettingsRows;
    if (pressed & 0x1000) return save(), 0;
    if (pressed & 0x4000) {
        if (row == settings_default) set_battle_defaults();
        if (ours(row) && setting_of(row) == to_misc) {  // a page of its own, the one GRAPHICS has its rows on
            st32(kOpen, kGraphicsPage), st32(kRow, first_of(kMisc)), g_enters = -1;
            return with_sound(c, 3);
        }
        return ours(row) ? 0x62C534 : 0;
    }
    if (repeated & 0x50) {
        do row = (row + (repeated & 0x40 ? 1 : kSettingsRows - 1)) % kSettingsRows;
        while (unused(row));
        st32(kRow, row);
        st32(ld32(kWork) + kSettingsRow, row == settings_default ? 2 : row == difficulty ? 0 : 1);
        Guest g(c);
        g.arg(0, row == settings_default || (ours(row) && setting_of(row) == to_misc) ? 0x1D : 0x1E), g.arg(1, 0x10), g.arg(2, 1), g.call(0x1B0660);  // the line at the foot of the picture
        return with_sound(c, 0);
    }
    if (pressed & 0xC00) {  // L1, R1: our other rows
        g_our_set = (g_our_set + (pressed & 0x800 ? 1 : kOurSets - 1)) % kOurSets;
        while (unused(row)) --row;
        st32(kRow, row);
        return with_sound(c, 0);
    }
    if (!ours(row)) return 0;
    return with_sound(c, (repeated & 0xA0) && change(setting_of(row), repeated & 0x20 ? 1 : -1) ? 0 : -1);
}
}

// The Settings page looks at the buttons. A sound is the game's 0x19A800, which returns to where the page's loop goes on (0x62C534).
std::uint32_t input(Cpu &c) {
    if (settings_page()) return settings_input(c);
    if (!page()) return 0;
    const std::uint32_t pressed = ld32(kPressed), repeated = ld32(kRepeated);
    int row = static_cast<int>(ld32(kRow)) % kAllRows, sound = -1;
    if (row != full_view) screens::g_at = -1;  // the page was left with Select + Start while the list was open
    if (screens::is_open()) {
        const int did = screens::buttons(pressed, repeated);
        return with_sound(c, did == screens::taken ? 3 : did == screens::nothing ? -1 : 0);
    }
    const int page_was = page_of(row);
    if (pressed & 0x4000) {
        if (leads(row)) st32(kRow, static_cast<std::uint32_t>(first_of(row + 1))), sound = 3;
        if (resets(row) && set_defaults(row)) sound = 3;
        if (row == full_view && screens::open()) sound = 3;
    } else if ((pressed & 0xC00) && page_was) {  // L1, R1: the page before, the next one
        st32(kRow, static_cast<std::uint32_t>(other_page(row, pressed & 0x800 ? 1 : -1)));
        sound = 0;
    } else if (pressed & 0x1000) {
        save();
        if (!page_was || page_was == kSamurai) return 0;  // the page's own way out
        if (page_was == kMisc) {  // back to SETTINGS, where it was opened
            std::uint32_t at = our_first;
            for (g_our_set = 0; at < our_last && setting_of(at) != to_misc;) ++at;
            st32(kOpen, kSettingsPage), st32(kRow, at);
            return with_sound(c, 4);
        }
        st32(kRow, static_cast<std::uint32_t>(page_was - 1)), sound = 4;  // back to the names
    } else if (repeated & 0x50) {
        st32(kRow, static_cast<std::uint32_t>(next_row(row, repeated & 0x40 ? 1 : -1)));
        sound = 0;
    } else if (repeated & 0xA0) {
        if (change(row, repeated & 0x20 ? 1 : -1)) sound = 0;
    }
    row = static_cast<int>(ld32(kRow)) % kAllRows;
    if (const int enters = leads(row) || resets(row); enters != g_enters) {  // the line at the foot of the picture
        g_enters = enters;
        Guest g(c);
        g.arg(0, enters ? 0x1D : 0x1E), g.arg(1, 0x10), g.arg(2, 1), g.call(0x1B0660);
    }
    return with_sound(c, sound);
}

// jal 0x153DA0 as in list_glow
std::uint32_t glow(Cpu &c) {
    if (settings_page()) {
        const std::uint32_t row = ld32(kRow) % kSettingsRows;
        set(c, 6, static_cast<std::uint32_t>(kSettingsY[row]));
        if (ours(row)) set(c, 2, end_of(setting_of(row)) + 7);
        return 0;
    }
    if (!page()) return 0;
    const int row = static_cast<int>(ld32(kRow)) % kAllRows;
    set(c, 6, static_cast<std::uint32_t>(label_y(row)));
    set(c, 2, end_of(row) + 7);
    return 0;
}

// The picture beside the list, a0 the state of the chosen row: ours are those of SCREEN ADJUST and, for SAMURAI WARRIORS, of SETTINGS. That one stands below our rows there.
// Where each stands is a list on the stack
std::uint32_t icon(Cpu &c) {
    if (!ready()) return 0;
    if (c.r[4].w[0] == kState) set(c, 4, kScreenAdjust);
    if (c.r[4].w[0] == kSamuraiState) set(c, 4, 0);
    if (c.r[4].w[0] == 0) st32(c.r[29].w[0] + 0x90, 192 + 78);
    return 0;
}

// The Settings page is about to draw the picture beside its rows and the rows. On the Graphics page ours instead (no picture, like the Sound
// page), and on to the end of the function
std::uint32_t draw(Cpu &) {
    if (settings_page()) {
        draw_settings();
        return ours(ld32(kRow)) ? 0x62CA8C : 0;
    }
    if (!page()) return 0;
    draw_page();
    return 0x62CC08;
}

}  // namespace menu

// ---------------------------------------------------------------- the Sound page
//
// The page (0x62E000) has five rows: the kind of sound, two volumes, the sound test and DEFAULT. Which of them stands in which row is in the menu's
// work area, their number behind it; where the rows are is in small tables of the overlay. Ours are numbers 5 and 6 and stand in the fourth and fifth row, a
// little closer together than the game's; the sound test with all that belongs to it moves down.
namespace sound_page {
namespace {
constexpr std::uint32_t kOrder = 0x18A60, kSoundRow = 0x1FA7C, kLabels = 0x11440, kLabelsSize = 0xF10, kFirstLine = 0x2E0;
constexpr std::uint32_t kLabelRows = 0x630EB0, kLineRows = 0x630ED0;       // where the five labels and the lines below them are
constexpr std::uint32_t kLowered = 0x05F30000, kLoweredRoom = 0x7000;      // the sound test's packets, moved
constexpr std::uint32_t kOurs = 5, kOurRow = 3, kOurRows = 2, kRowsNow = 5 + kOurRows, kTestQuads = 0x289;
constexpr int kFirstY = 86, kOurY[kOurRows] = {172, 197}, kLower = 46;  // (not lower: the list of the sound test has to reach the row DEFAULT, by which 16:9 knows that they belong together)
constexpr std::uint32_t kTestRow = 200, kGlowY[kRowsNow] = {88, 118, 148, 174, 199, 224, 362};
bool here() { return ready() && ld32(kMenu + 4) >= 6 && ld32(0x62E000) == 0x27BDFF50u; }
int on_ours() {  // which of our rows is chosen, or -1
    const std::uint32_t w = ld32(kWork), i = ld32(w + kSoundRow) - kOurRow;
    return here() && i < kOurRows && ld32(w + kOrder + (kOurRow + i) * 4) == kOurs + i ? sounds_at_once + static_cast<int>(i) : -1;
}
}

// The page is about to be made: the sound test's row is one lower
std::uint32_t opens(Cpu &) {
    if (!here()) return 0;
    for (const std::uint32_t table : {kLabelRows, kLineRows}) st32(table + 3 * 4, kTestRow + kLower);
    return 0;
}

// It is made: our rows come in between. The number of rows behind the list is only read to look for the first three
std::uint32_t opened(Cpu &) {
    if (!here()) return 0;
    const std::uint32_t order = ld32(kWork) + kOrder;
    st32(order + 12, kOurs), st32(order + 16, kOurs + 1), st32(order + 20, 3), st32(order + 24, 4);
    return 0;
}

// Down is (row + 1) % 5 and up (row + 4) % 5, with a0 the sum and v1 the number of rows
std::uint32_t down(Cpu &c) {
    if (here()) set(c, 3, kRowsNow);
    return 0;
}
std::uint32_t up(Cpu &c) {
    if (here()) set(c, 4, c.r[4].w[0] + kOurRows), set(c, 3, kRowsNow);
    return 0;
}

std::uint32_t defaults(Cpu &) {
    if (here()) set_sound_defaults();
    return 0;
}

// The row that is chosen looks at left and right; for a row it does not know the page then does nothing
std::uint32_t input(Cpu &c) {
    const int row = on_ours();
    if (row < 0) return 0;
    const std::uint32_t repeated = ld32(kRepeated);
    if ((repeated & 0xA0) && change(row, repeated & 0x20 ? 1 : -1)) {
        Guest g(c);
        g.arg(0, 0), g.call(0x19A800);  // the sound of a change
    }
    return 0;
}

// The glow behind the row: where each row is and how wide each label are two lists on the stack
std::uint32_t glow(Cpu &c) {
    if (!here()) return 0;
    const std::uint32_t sp = c.r[29].w[0];
    for (std::uint32_t i = 0; i < kRowsNow; ++i) st32(sp + 0x70 + i * 4, kGlowY[i]);
    for (std::uint32_t i = 0; i < kOurRows; ++i) st32(sp + 0x90 + (kOurs + i) * 4, end_of(sounds_at_once + static_cast<int>(i)) + 7);
    return 0;
}

// The labels and values are in the drawing list: ours too
std::uint32_t draw(Cpu &) {
    if (!here()) return 0;
    const std::uint32_t w = ld32(kWork), buffer = ld32(kBuffer) & 1, alpha = ld8(w + kFade);
    const std::uint64_t letters = send_letters();
    Packet a(kPackets + buffer * kPacketRoom);
    for (std::uint32_t i = 0; i < kOurRows; ++i) {
        const int row = sounds_at_once + static_cast<int>(i), value = i ? settings().reach : settings().sounds;
        sprite(a, letters, label_box(row), {74, kOurY[i], 256, kLabelRow}, grey(row, alpha));
        underline(a, w + kLabels + buffer * kLabelsSize + kFirstLine, kFirstY, kOurY[i], alpha);
        bar(a, kOurY[i], value, i ? kMostReach : kMostSounds, grey(row, alpha));
        text(a, std::to_string(value) + "x", 560, kOurY[i] + 6, 60, grey(row, alpha));
    }
    const std::uint32_t quads = a.close();
    link(a.start, quads);
    return 0;
}

// jal 0x102DC0(list, packet a1, quadwords a2): the two packets of the sound test
std::uint32_t test_drawn(Cpu &c) {
    if (!here()) return 0;
    const std::uint32_t quads = c.r[6].w[0], to = kLowered + (ld32(kBuffer) & 1) * kLoweredRoom + (quads == kTestQuads ? 0 : kTestQuads * 16);
    lowered(c.r[5].w[0], quads, to, kLower);
    set(c, 5, to);
    return 0;
}

std::uint32_t leaves(Cpu &) {
    if (here()) graphics::save();
    return 0;
}
}  // namespace sound_page

void menu::every_frame() { renew_lettering(); }

void open_settings(const std::string &path) {
    g_file = path;
    std::FILE *f = path.empty() ? nullptr : os::open(path, "rb");
    if (!f) return;
    Settings &s = chosen();
    char line[256], name[64];
    int value;
    bool reach_known = false, smooth = false, stepped = false, occlusion = false, as_it_was = false;
    s.sounds = 0, s.power = 0;
    while (std::fgets(line, sizeof line, f)) {
        if (std::sscanf(line, " %63[a-z_] = %d", name, &value) != 2) continue;
        const std::string n = name;
        if (n == "view_distance") s.level_view = std::clamp(value, 1, 5);
        else if (n == "steady_fog") s.steady_fog = value != 0;
        else if (n == "troop_distance") s.troop_view = std::clamp(value, 1, 5);
        else if (n == "soldiers") s.troops = std::clamp(value, 24, 384);
        else if (n == "squad_size") s.squad = value <= 0 ? 0 : std::clamp(value, 10, 20);
        else if (n == "field_of_view") s.fov = graphics::kFov + (std::clamp(value, graphics::kFov, graphics::kFovMost) - graphics::kFov) / graphics::kFovStep * graphics::kFovStep;
        else if (n == "original_game") as_it_was = value != 0;  // files up to 1.13: a switch that turned everything off and kept the rest of the file for later
        else if (n == "camera_height") s.height = std::clamp(value, 0, graphics::kHeights);
        else if (n == "texture_filter")
            for (s.filter = 0; s.filter < graphics::kFilters && static_cast<int>(graphics::filter_places(s.filter + 1)) <= value;) ++s.filter;
        else if (n == "detail_distance") s.detail = std::clamp(value, 1, 5);
        else if (n == "animation_detail") s.animation = std::clamp(static_cast<int>(value), 0, 4);
        else if (n == "scenery_detail") s.objects = std::clamp(value, 0, 5);
        else if (n == "turn_speed") s.turn_speed = kTurnSpeeds[std::lower_bound(kTurnSpeeds, kTurnSpeeds + kTurnSteps - 1, static_cast<int>(value)) - kTurnSpeeds];
        else if (n == "turn_camera") s.turn = std::clamp(static_cast<int>(value), 0, 2);
        else if (n == "center_camera") s.center = value != 0;
        else if (n == "attack_centering") s.center_attack = value != 0;
        else if (n == "cpu_power") s.power = std::clamp(value, 1, 4);
        else if (n == "mass_battles") s.crowded = value != 0;
        else if (n == "horse_whistle") s.whistle = std::clamp(static_cast<int>(value), 0, 2);
        else if (n == "unique_officers") s.unique = value != 0;
        else if (n == "samurai") s.samurai = value != 0;
        else if (n == "skip_silent_scenes") s.skip_silent = value != 0;
        else if (n == "turn_lock") s.turn_lock = value != 0;
        else if (n == "names_and_life") s.names = std::clamp(static_cast<int>(value), 0, 2);
        else if (n == "ally_bars") s.ally_bars = value != 0;
        else if (n == "bars_by_distance") s.bars_by_distance = value != 0;
        else if (n == "fps_display") s.fps_shown = value != 0;
        else if (n == "locked_characters") s.locked = value != 0;
        else if (n == "morale_row") s.morale_row = value != 0;
        else if (n == "clash_bar") s.clash_bar = value != 0;
        else if (n == "scene_bars") s.scene_bars = value != 0;
        else if (n == "gate_walls") s.gate_walls = value != 0;
        else if (n == "clash_camera") s.clash_camera = value != 0;
        else if (n == "clash_shockwave") s.clash_wave = value != 0;
        else if (n == "health_bars") s.bars = std::clamp(static_cast<int>(value), 0, 2);
        else if (n == "squad_bars") s.bars = value != 0;  // (the tenth package of 1.22, never public)
        else if (n == "musou_pause") s.musou_pause = value != 0;
        else if (n == "charge_reward") s.charge_reward = value != 0;
        else if (n == "smarter_cpu") s.smart_cpu = value != 0;
        else if (n == "weapon_loot") s.loot = value != 0;
        else if (n == "rare_weapon_loot") s.rare_loot = value != 0;
        else if (n == "stage_difficulty") s.stage_choice = value != 0;
        else if (n == "bodyguard_force") s.force = value != 0;
        else if (n == "empires_bodyguards") s.empires_force = value != 0;
        else if (n == "battle_fixes") s.fixes = value != 0;
        else if (n == "defeat_scenes") s.defeat_scenes = value != 0;
        else if (n == "sounds_at_once") s.sounds = std::clamp(value, 1, kMostSounds);
        else if (n == "sound_distance") s.reach = std::clamp(value, 1, kMostReach);
        else if (n == "shadow_distance") s.shadow_reach = std::clamp(value, 1, graphics::kLevels), reach_known = true;
        else if (n == "shadows") s.shadows = std::clamp(value, 0, graphics::kLevels);
        else if (n == "ambient_occlusion") s.shade = std::clamp(value, 0, graphics::kLevels), occlusion = true;
        else if (n == "ambient_shade" && !occlusion) s.shade = std::clamp(value, 0, graphics::kLevels);  // its name up to 1.7
        else if (n == "depth_of_field") s.lens = std::clamp(value, 0, graphics::kLevels);
        else if (n == "lighting") s.light = std::clamp(value, 0, graphics::kLevels);
        else if (n == "surfaces") s.surfaces = std::clamp(value, 0, graphics::kLevels);
        else if (n == "glow") s.glow = std::clamp(value, 0, graphics::kLevels);
        else if (n == "colors") s.colors = std::clamp(value, 0, graphics::kLevels);
        else if (n == "sunbeams") s.sunbeams = value != 0;
        else if (n == "anti_aliasing") s.edges = std::clamp(value, 0, graphics::kLevels), stepped = true;
        else if (n == "smooth_edges") smooth = value != 0;  // files of 1.2 and before: on or off
        else if (n == "vsync") s.vsync = value != 0;
        else if (n == "full_screen") s.full = std::clamp(static_cast<int>(value), 0, 2);
        else if (n == "exclusive_width") full_screen::width = std::clamp(static_cast<int>(value), 0, 16384);
        else if (n == "exclusive_height") full_screen::height = std::clamp(static_cast<int>(value), 0, 16384);
        else if (n == "exclusive_hertz") full_screen::hertz = std::clamp(static_cast<int>(value), 0, 1000);
        else if (n == "frame_skip") s.frame_skip = value != 0;
        else if (n == "fps_unlock")
            for (s.fps = 0; s.fps < graphics::kFpsSteps && graphics::kFps[s.fps + 1] <= value;) ++s.fps;
        else if (n == "upscaling") s.upscaling = std::clamp(value, 0, 1);
        else if (n == "xbox_buttons") s.xbox = value != 0;
        else if (n == "vulkan") s.vulkan = value != 0;
    }
    std::fclose(f);
    if (!reach_known) s.shadow_reach = s.shadows >= 3 ? 3 : 2;  // up to 1.21 it hung on how fine they are
    if (smooth && !stepped) s.edges = graphics::smooth_edges_were(s);
    if (!s.sounds) s.sounds = larger(s) ? kMostSounds : 1;  // a file from before there was this setting
    if (!s.power) s.power = heavier(s) ? kMorePower : 1;
    if (s.power == 3 && heavier(s)) s.power = kMorePower;  // what larger battles were given by themselves up to 1.21
    if (as_it_was) {  // who played with it goes on as before: all of that is off now, only how the picture gets to the screen stays
        Settings o;
        o.whistle = 0, o.fixes = false, o.upscaling = s.upscaling, o.vsync = s.vsync, o.frame_skip = s.frame_skip, o.vulkan = s.vulkan, o.full = s.full;
        s = o;
        std::fprintf(stderr, "[graphics] original_game = 1 in the settings: everything is as in the original\n");
    }
    want_graphics_api(s.vulkan);
    set_vsync(s.vsync);
    if (s.full) full_screen::set(s.full);
    set_frame_skip(s.frame_skip);
    set_upscaling(s.upscaling);
    settings_from_environment();
    graphics::set_fps(settings().fps);
    icons::start();
    enhanced::every_frame();  // the graphics card makes the programs for them before the first picture
}

}  // namespace dw4ce
