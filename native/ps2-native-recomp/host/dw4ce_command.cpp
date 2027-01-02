// COMMAND: what was UNIT INFO in the pause of a battle (the owner, 2027-01-01: as in the Empires of Dynasty Warriors 5). The page is the game's own (XL 0x224D10), with everything it
// shows. Cross on an officer of one's own side opens four orders: ATTACK an officer, DEFEND an officer, MOVE to a spot, and back to what he would do by himself. Square is what Cross was,
// the officers under a commander; they take orders as well. Whom or where is chosen on the map of the page with its yellow pin.
//
// How he obeys. A squad has a state (+0x53), a squad it is set on (+4) or a place to go to (+0x28, +0x48), and the game finds the way from one piece of land to the next. An order is
// nothing else: 1 goes for a squad of the other side, 3 stays with one of its own, 2 goes to a place and stays. What the squad had before is kept and given back when the order is done.
// On the way he takes no notice of the enemy (0x40, as the game does with bodyguards who were left behind), else every squad he meets would keep him.
//
// What the stage wants of him meanwhile is not lost. It asks "whoever does 2 does 1 from now on" (0x185240): while it asks, he has his own state. Whatever else changes in his record is
// taken for his own orders, and he gets ours again. When he is to leave the field he leaves.
//
// A spot is held until he is told something else or falls (the owner's side gave the order and can take it back): he fights who comes near it, and pursues nobody.
//
// The orders lie in the console's memory (own::kCommand), so a saved state has them. Before a battle is written down to be continued later everybody gets his own orders back.
//
// DW4_COMMAND_LOG=1: where everybody is who has an order, every two seconds. DW4_COMMAND=<picture>:<squad>:<1 attack, 2 defend, 3 move, 4 back, 5 loses so much life>:<squad, x or life>[:<z>][+...]:
// orders for tests, by the battle's own pictures, squads of the player's side.
#include "dw4ce_command.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_force_where.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_loot.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace dw4ce::command {

using namespace ps2;

namespace {

#define ENTER(address) address##u
constexpr std::uint32_t kReturn = 1u;

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void stf(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }
bool on() { return complete_edition() && !settings().original; }

// Where both games have what the page needs; the same page, but Empires shows no officers under a commander
struct Places {
    std::uint32_t name, play_sound, hint, hints;  // (side, squad): its name; (which); (which, depth, 1): a line of buttons; the table of their texts
    std::uint32_t unit_hint, officer_hint;        // the page's own two
    std::uint32_t pressed, repeated;
    std::uint32_t entry_count, entry_ids, resume;  // the menu that is open: its entries, and the number of the one only the pause has
    std::uint32_t entries, entry_size, entry_state, word;  // of each entry; word: where its packet has the picture of the word, and behind that its colour and corners
    std::uint32_t listed, groups, shown_side, shown_under, under_squads;  // of the page
    std::uint32_t pin, camera, middle, moves, from_above;  // of the map
    std::uint32_t players, player_size, player_side;  // the players, and where each has his side; his squad is behind it
    std::uint32_t commander, is_player, shows, beats, many_under, under;
    std::uint32_t wall, gate;     // (a piece of land, the next one): is the way between them shut
    std::uint32_t loop, picture;  // where the page begins anew, and the routine that makes a picture
};
extern const Places kXlPlaces, kEmpiresPlaces;
bool empires() { return running() == Game::Empires; }
const Places &at() { return empires() ? kEmpiresPlaces : kXlPlaces; }

// ---------------------------------------------------------------- the orders

enum Kind : std::uint32_t { none, attack, defend, move };
constexpr std::uint32_t kTarget = 4, kPlace = 0x10, kWalks = 0x18, kPoint = 0x28, kCell = 0x48, kPost = 0x4C, kSide = 0x4E, kNumber = 0x4F, kPeople = 0x50, kState = 0x53, kLife = 0x3A, kMostLife = 0x3C, kFlags = 0x5C, kSmall = 0x64;
constexpr std::uint32_t kFallen = 2, kFollows = 4, kBeaten = 0x20, kPassive = 0x40, kUntouched = 0x80, kToPoint = 0x200;

// One order, 0x40 bytes
constexpr std::uint32_t kMagic = 0x444D4343, kHead = own::kCommand.at, kOrders = kHead + 0x40, kOrder = 0x40, kMost = 40;
struct Order {
    std::uint32_t squad = 0, kind = none, target = 0;
    float x = 0, z = 0;
    std::uint32_t own_target = 0, own_flags = 0, own_cells = 0;  // what he had before: cells is +0x48 and +0x4A
    float own_x = 0, own_z = 0;
    std::uint32_t flags = 0;     // of the order
    std::uint32_t since = 0;     // on the way: pictures until he may stop and fight again
    float was_x = 0, was_z = 0;  // where his walk last got on
    std::uint16_t still = 0, life = 0;  // for how long he has not; his squad's life when he was last let go on
    std::uint32_t own_state = 0;
};
static_assert(sizeof(Order) == kOrder);
constexpr std::uint32_t kGiven = 1, kThere = 2, kHurries = 4, kVisited = 8, kWaits = 16;  // he has it; he is where he was sent; he is on the way; an enemy is near the spot he holds; he stands before a shut gate
constexpr float kHolds = 2000;  // so far around his spot he fights, and goes back from further out

Order load(std::uint32_t i) {
    struct Words { std::uint32_t w[kOrder / 4]; } words;
    for (std::uint32_t k = 0; k < kOrder / 4; ++k) words.w[k] = ld32(kOrders + i * kOrder + k * 4);
    return std::bit_cast<Order>(words);
}
void store(std::uint32_t i, const Order &o) {
    struct Words { std::uint32_t w[kOrder / 4]; };
    const Words words = std::bit_cast<Words>(o);
    for (std::uint32_t k = 0; k < kOrder / 4; ++k) st32(kOrders + i * kOrder + k * 4, words.w[k]);
}
std::uint32_t count() { return ld32(kHead) == kMagic ? std::min(ld32(kHead + 4), kMost) : 0; }
void set_count(std::uint32_t n) { st32(kHead, kMagic), st32(kHead + 4, n); }
int find(std::uint32_t squad) {
    for (std::uint32_t i = 0, n = count(); i < n; ++i)
        if (ld32(kOrders + i * kOrder) == squad) return static_cast<int>(i);
    return -1;
}
void drop(std::uint32_t i) {
    const std::uint32_t last = count() - 1;
    if (i != last) store(i, load(last));
    set_count(last);
}
std::uint32_t squad_at(std::uint32_t side, std::uint32_t number) { return here().squads + (side * 255 + number) * kSquadSize; }
bool gone(std::uint32_t squad) { return !ld8(squad + kPeople) || ld32(squad + kFlags) & (kFallen | kBeaten); }
std::uint32_t side_of(std::uint32_t squad) { return ld8(squad + kSide); }
std::string name_of(const Cpu &c, std::uint32_t squad) {
    Guest g(c);
    g.arg(0, side_of(squad)), g.arg(1, ld8(squad + kNumber));
    std::string s;
    for (std::uint32_t p = g.call(at().name); p && s.size() < 30 && ld8(p); ++p) s += static_cast<char>(ld8(p));
    return s;
}
std::string in_words(const Cpu &c, const Order &o) { return o.kind == attack ? "Attack " + name_of(c, o.target) : o.kind == defend ? "Defend " + name_of(c, o.target) : "Move"; }
void say(const Cpu &c, const Order &o, const char *what) {
    std::fprintf(stderr, "[command] %llu: %s (squad %u of side %u, at %.0f %.0f): %s, %s\n", static_cast<unsigned long long>(frame_count()), name_of(c, o.squad).c_str(), ld8(o.squad + kNumber), side_of(o.squad),
                 static_cast<double>(ldf(o.squad + kPlace)), static_cast<double>(ldf(o.squad + kPlace + 4)), in_words(c, o).c_str(), what);
}

// On the way he takes no notice of the enemy, but whoever loses a twelfth of his men to somebody who follows him turns round and fights, for a quarter of a minute, and then goes on for ten
// seconds at least
constexpr std::uint32_t kFights = 900, kGoesOn = 600;
bool passive(const Order &o) { return o.flags & kWaits ? false : o.flags & kHurries ? o.since <= kGoesOn : o.flags & kThere && !(o.flags & kVisited); }
// Whoever waits before a gate fights meanwhile
void waits(Order &o, bool now) {
    const bool was = passive(o);
    o.flags = now ? o.flags | kWaits : o.flags & ~kWaits;
    if (passive(o) != was) st32(o.squad + kFlags, ld32(o.squad + kFlags) ^ kPassive);
}
// Is a squad of the other side near his spot? Else he takes no notice of them: the game would send him after whoever is within 4,000
bool visited(const Order &o) {
    for (std::uint32_t i = 0; i < 255; ++i)
        if (const std::uint32_t s = squad_at(side_of(o.squad) ^ 1, i); ld8(s + kPeople) && std::hypot(ldf(s + kPlace) - o.x, ldf(s + kPlace + 4) - o.z) < kHolds) return true;
    return false;
}

// Does he stand before a gate that is shut? Then he waits until it opens, as everybody does in these games
bool before_a_gate(const Cpu &c, std::uint32_t squad) {
    Guest g(c);
    for (const std::uint32_t f : {at().wall, at().gate})
        if (g.arg(0, squad + 0x42), g.arg(1, squad + 0x44), g.call(f)) return true;
    return false;
}

void keep_own(Order &o) {
    const std::uint32_t s = o.squad;
    o.own_state = ld8(s + kState), o.own_target = ld32(s + kTarget), o.own_flags = ld32(s + kFlags) & (kFollows | kToPoint | kPassive | kUntouched);
    o.own_x = ldf(s + kPoint), o.own_z = ldf(s + kPoint + 4), o.own_cells = ld32(s + kCell);
}
std::uint32_t wanted_state(const Order &o) { return o.kind == attack ? 1 : o.kind == defend ? 3 : 2; }
// Who goes to a place is set on himself: the game sends whoever waits somewhere forward once the squad he is set on has fallen
std::uint32_t wanted_target(const Order &o) { return o.kind == move ? o.squad : o.target; }

// again: he had it, and somebody else has changed his record: Empires sends every officer somewhere once a second. Then his people are not made to begin anew
void give(const Cpu &c, Order &o, bool again = false) {
    const std::uint32_t s = o.squad;
    Guest g(c);
    const auto call = [&](std::uint32_t f, std::uint32_t a, std::uint32_t b) { g.arg(0, a), g.arg(1, b), g.call(f); };
    const force::Where &w = force::where();
    const std::uint32_t now = ld32(s), small = ld8(s + kSmall);
    const bool fights = again && (small == 6 || small == 7) && is_squad(now) && side_of(now) != side_of(s);
    st32(s + kFlags, ld32(s + kFlags) & ~(kPassive | kUntouched | kToPoint));
    st16(s + kPost, 0);  // nowhere to go back to after a fight
    if (again) st8(s + kState, static_cast<std::uint8_t>(wanted_state(o)));
    else call(w.state_given, s, wanted_state(o));
    call(w.step, s, 0);
    call(w.target_now, s, wanted_target(o)), call(w.target_given, s, wanted_target(o));
    if (o.kind == move) g.argf(0, o.x), g.argf(1, o.z), g.arg(0, s), g.call(w.to_point);
    else call(w.goes_along, s, 1);
    if (passive(o)) st32(s + kFlags, ld32(s + kFlags) | kPassive);
    else if (fights) st32(s, now), st8(s + kSmall, static_cast<std::uint8_t>(small));  // he does not break off
    if (!again) o.was_x = ldf(s + kWalks), o.was_z = ldf(s + kWalks + 4), o.still = 0, o.life = static_cast<std::uint16_t>(ld16(s + kLife));
    o.flags |= kGiven;
}
void give_back(const Cpu &c, const Order &o) {
    const std::uint32_t s = o.squad;
    Guest g(c);
    const auto call = [&](std::uint32_t f, std::uint32_t a, std::uint32_t b) { g.arg(0, a), g.arg(1, b), g.call(f); };
    call(force::where().state_given, s, o.own_state), call(force::where().step, s, 0);
    st32(s, o.own_target), st32(s + kTarget, o.own_target);
    stf(s + kPoint, o.own_x), stf(s + kPoint + 4, o.own_z), st16(s + kCell, static_cast<std::uint16_t>(o.own_cells));
    st32(s + kFlags, (ld32(s + kFlags) & ~(kFollows | kToPoint | kPassive | kUntouched)) | o.own_flags);
    // who had a post goes back to where he stood; the others go for whom they were set on
    const bool marches = o.own_state == 1 || o.own_state == 3 || o.own_state == 6 || o.own_state == 9;
    st16(s + kPost, marches ? 0 : static_cast<std::uint16_t>(o.own_cells >> 16));
}

void order(const Cpu &c, Order o) {
    const int old = find(o.squad);
    if (o.kind == none) {
        if (old < 0) return;
        const Order was = load(static_cast<std::uint32_t>(old));
        if (was.flags & kGiven) give_back(c, was);
        say(c, was, "taken back"), drop(static_cast<std::uint32_t>(old));
        return;
    }
    if (old < 0 && count() >= kMost) return;
    if (old >= 0) {  // what he had by himself stays what it was
        const Order was = load(static_cast<std::uint32_t>(old));
        o.own_state = was.own_state, o.own_target = was.own_target, o.own_flags = was.own_flags, o.own_x = was.own_x, o.own_z = was.own_z, o.own_cells = was.own_cells;
    } else {
        if (ld32(kHead) != kMagic && (ld32(kHead) || ld32(kHead + 4))) std::fprintf(stderr, "[command] something lies at our place in the memory: %08X %08X\n", ld32(kHead), ld32(kHead + 4));
        keep_own(o);
    }
    o.flags = 0;
    const std::uint32_t place = old >= 0 ? static_cast<std::uint32_t>(old) : count();
    store(place, o);
    if (old < 0) set_count(place + 1);
    say(c, o, old >= 0 ? "another order" : "ordered");
}

float away(const Order &o) {
    const float x = o.kind == move ? o.x : ldf(o.target + kPlace), z = o.kind == move ? o.z : ldf(o.target + kPlace + 4);
    return std::hypot(x - ldf(o.squad + kPlace), z - ldf(o.squad + kPlace + 4));
}
// From how near on he looks at the enemy again, and from how far on no longer. The game's squads go for whoever is within four pieces of 1,000,
// so who looks up too early is held by the first who stands beside the way (2027-01-01: at 3,500 he never came to the one he was sent to)
struct Reach {
    float near, far;
};
Reach reach(const Order &o) { return o.kind == move ? Reach{400, kHolds} : o.kind == defend ? Reach{1000, 2500} : Reach{1200, 3000}; }

void tests(const Cpu &c) {
    static const char *list = std::getenv("DW4_COMMAND");
    static std::uint64_t pictures = 0;
    if (!list) return;
    ++pictures;
    if (const std::uint32_t k = character_of(ld32(here().players)); k != kNobody) st16(character(k) + 0x1DE, std::max<std::uint16_t>(ld16(character(k) + 0x1DE), 300));  // the player lives
    for (const char *p = list; *p;) {
        unsigned when = 0, squad = 0, kind = 0;
        float a = 0, b = 0;
        if (std::sscanf(p, "%u:%u:%u:%f:%f", &when, &squad, &kind, &a, &b) >= 4 && when == pictures) {
            Order o;
            o.squad = squad_at(0, squad);
            if (kind == 5) st16(o.squad + kLife, static_cast<std::uint16_t>(ld16(o.squad + kLife) - static_cast<int>(a)));
            else if (o.kind = kind & 3, o.x = a, o.z = b, true) {
                if (o.kind != move) o.target = squad_at(o.kind == attack ? 1 : 0, static_cast<std::uint32_t>(a));
                order(c, o);
            }
        }
        while (*p && *p != '+') ++p;
        p += *p == '+';
    }
}

// ---------------------------------------------------------------- the page

enum class Step { closed, menu, picking };
constexpr int kZ = 0xFFC0, kRowHigh = 22, kRows = 4, kMenuX = 152, kMenuY = 98, kMenuWide = 138;
constexpr std::uint32_t kOurs = 2;  // the number of our entry, in both games
constexpr std::uint32_t kText = own::kCommand.at + 0x1000, kPackets = own::kCommand.at + 0x2000, kPacketRoom = 0x7000;
constexpr std::uint32_t kLine = own::kCommand.at + 0x1F00;  // where the text of a line of buttons of ours is written, for Empires

struct Target {
    std::uint32_t side = 0, squad = 0;
    int at = -1, under = -1;  // his place in the list of his side, and under his commander; at -1: a player, who is in no list
    float x = 0, z = 0;       // on the map, where 1 is 100
};
struct Page {
    Step step = Step::closed;
    int row = 0;
    std::uint32_t player = 0, side = 0, squad = 0;
    int at = 0, under = -1;
    Kind kind = none;
    std::vector<Target> targets;
    int candidate = -1;
    bool allowed = false, shut = false;  // is there a way for him, and is a gate on it shut just now
    float x = 0, z = 0, speed = 0;
} g;

std::uint64_t g_paused = 0;  // when a picture of the pause was made last
int g_since = 100;  // pictures drawn since the page was here last
bool here_again() { return std::exchange(g_since, 0) > 2; }  // it has just been opened
const Target &target(int i) { return g.targets[static_cast<std::size_t>(i)]; }

void sound(const Cpu &c, std::uint32_t which) {
    Guest q(c);
    q.arg(0, which), q.call(at().play_sound);
}
// Is the menu that is open the one of the pause? It has RESUME, that of the briefing has START
bool in_the_pause() {
    for (std::uint32_t i = 0; i < std::min(ld32(at().entry_count), 10u); ++i)
        if (ld32(at().entry_ids + i * 4) == at().resume) return true;
    return false;
}
void hint(const Cpu &c, std::uint32_t which);
std::uint32_t players() { return two_players() ? 2 : 1; }
bool is_player(std::uint32_t squad) {
    for (std::uint32_t p = 0; p < players(); ++p)
        if (squad == squad_at(ld8(at().players + p * at().player_size + at().player_side), ld8(at().players + p * at().player_size + at().player_side + 1))) return true;
    return false;
}
std::uint32_t group_at(std::uint32_t side, int place) { return ld32(at().groups + side * 0x28 + static_cast<std::uint32_t>(place) * 4); }
std::uint32_t commander(const Cpu &c, std::uint32_t side, int place) {
    Guest q(c);
    q.arg(0, side), q.arg(1, group_at(side, place));
    return squad_at(side, q.call(at().commander) & 0xFF);
}
// The sign of a commander on the map: 1 it beats, 0 it does not
void beats(const Cpu &c, const Target &t, std::uint32_t how) {
    if (t.at < 0) return;
    Guest q(c);
    q.arg(0, t.side), q.arg(1, group_at(t.side, t.at));
    const std::uint32_t player = q.call(at().is_player);
    if (player == 2) q.arg(0, t.side), q.arg(1, group_at(t.side, t.at));
    else q.arg(0, 2), q.arg(1, player);
    q.arg(2, how), q.call(at().beats);
}
// The page's own routine shows an officer: his face, his men and who is under him, and the map goes to him
void shows(const Cpu &c, const Target &t, std::uint32_t pictures) {
    if (t.at < 0) return;
    Guest q(c);
    q.arg(0, t.side), q.arg(1, static_cast<std::uint32_t>(t.at)), q.arg(2, pictures), q.call(at().shows);
    if (at().shown_under) st32(at().shown_under, t.under < 0 ? 6 : static_cast<std::uint32_t>(t.under));
}
void pin(float x, float z, float size, std::uint32_t how) { stf(at().pin + 0x10, x), stf(at().pin + 0x18, z), stf(at().pin + 0x28, size), st32(at().pin + 0x2C, how); }

void find_targets(const Cpu &c) {
    g.targets.clear();
    const std::uint32_t side = g.kind == attack ? g.side ^ 1 : g.side;
    const auto add = [&](std::uint32_t squad, int place, int under) {
        if (squad == g.squad || !ld8(squad + kPeople) || std::any_of(g.targets.begin(), g.targets.end(), [&](const Target &t) { return t.squad == squad; })) return;
        g.targets.push_back({side, squad, place, under, ldf(squad + kPlace) / 100, ldf(squad + kPlace + 4) / 100});
    };
    for (int i = 0; i < static_cast<int>(std::min(ld32(at().listed + side * 4), 10u)); ++i) {
        add(commander(c, side, i), i, -1);
        Guest q(c);
        q.arg(0, side), q.arg(1, group_at(side, i));
        const int n = static_cast<int>(std::min(q.call(at().many_under), 6u));
        for (int k = 0; k < n; ++k) {
            q.arg(0, side), q.arg(1, group_at(side, i)), q.arg(2, static_cast<std::uint32_t>(k));
            add(squad_at(side, q.call(at().under) & 0xFF), i, k);
        }
    }
    for (std::uint32_t p = 0; p < players(); ++p)
        if (const std::uint32_t his = at().players + p * at().player_size + at().player_side; ld8(his) == side) add(squad_at(side, ld8(his + 1)), -1, -1);
}

Target ordered_one() { return {g.side, g.squad, g.at, g.under, ldf(g.squad + kPlace) / 100, ldf(g.squad + kPlace + 4) / 100}; }

// Can he get there? Ground to stand on, and a way of the game's soldiers from one piece of land to the next
bool way_there(const Cpu &c, float x, float z) {
    g.shut = false;
    if (x < 0 || z < 0 || x > 155000 || z > 155000) return false;
    Guest q(c);
    stf(q.scratch, x), stf(q.scratch + 4, z), q.arg(0, q.scratch);
    if (!q.call(force::where().can_stand)) return false;
    const auto cell = [](float v) { return static_cast<std::uint8_t>(v / 5000); };
    std::uint8_t cx = cell(ldf(g.squad + kPlace)), cz = cell(ldf(g.squad + kPlace + 4));
    const std::uint8_t gx = cell(x), gz = cell(z);
    for (int n = 0; n < 60; ++n) {
        if (cx == gx && cz == gz) return true;
        st8(q.scratch, cx), st8(q.scratch + 1, cz), st8(q.scratch + 4, gx), st8(q.scratch + 5, gz);
        q.arg(0, q.scratch), q.arg(1, q.scratch + 4), q.arg(2, q.scratch + 8), q.call(force::where().next_cell);
        const auto nx = static_cast<std::uint8_t>(ld8(q.scratch + 8)), nz = static_cast<std::uint8_t>(ld8(q.scratch + 9));
        if (nx == cx && nz == cz) return false;
        for (const std::uint32_t f : {at().wall, at().gate}) q.arg(0, q.scratch), q.arg(1, q.scratch + 8), g.shut |= q.call(f) != 0;
        cx = nx, cz = nz;
    }
    return false;
}

void candidate(const Cpu &c, int which) {
    if (which == g.candidate) return;
    if (g.candidate >= 0) beats(c, target(g.candidate), 0);
    g.candidate = which;
    if (which >= 0) shows(c, target(which), 1), st32(at().moves, 0);  // the map follows the pin, not him
}
// The map as the page shows it when it goes to somebody: from above, he a little over the middle
void map_to(float x, float z, bool begins) {
    const std::uint32_t kMiddle = at().middle, kCamera = at().camera, kMoves = at().moves, kFromAbove = at().from_above;
    const float to[] = {x - ldf(kMiddle), 0, z - ldf(kMiddle + 4) - 50};
    if (begins) {
        st32(kMoves, 1), st32(kMoves + 4, 16), st32(kMoves + 8, 0), st32(kMoves + 12, 1), st32(kMoves + 16, 1);
        for (std::uint32_t i = 0; i < 16; i += 4) st32(kCamera + 0x20 + i, ld32(kCamera + i)), st32(kCamera + 0x30 + i, ld32(kCamera + 0x10 + i)), st32(kCamera + 0x40 + i, ld32(kFromAbove + i));
        for (std::uint32_t i = 0; i < 3; ++i) stf(kCamera + 0x50 + i * 4, to[i]);
        st32(kCamera + 0x5C, 0x3F800000);
    } else if (!ld32(kMoves)) {
        for (const std::uint32_t i : {0u, 2u}) {
            const float now = ldf(kCamera + 0x10 + i * 4);
            stf(kCamera + 0x10 + i * 4, now + (to[i] - now) * 0.2f);
        }
    }
}

void begin_picking(const Cpu &c, Kind kind) {
    g.kind = kind, g.step = Step::picking, g.candidate = -1, g.speed = 0, g.allowed = false;
    beats(c, ordered_one(), 0);
    if (kind == move) g.targets.clear();
    else find_targets(c);
    const Target me = ordered_one();
    g.x = me.x, g.z = me.z;
    if (!g.targets.empty()) {  // the nearest of them
        const auto far = [&](const Target &t) { return std::hypot(t.x - me.x, t.z - me.z); };
        const auto it = std::min_element(g.targets.begin(), g.targets.end(), [&](const Target &a, const Target &b) { return far(a) < far(b); });
        g.x = it->x, g.z = it->z, candidate(c, static_cast<int>(it - g.targets.begin()));
    }
    map_to(g.x, g.z, true);
    hint(c, at().officer_hint);
}
// Back to the officer who gets the orders, as the page had him
void end_picking(const Cpu &c, Step to) {
    candidate(c, -1);
    const Target me = ordered_one();
    shows(c, me, 16);
    if (g.under >= 0) beats(c, me, 0), pin(me.x, me.z, 1, 1), map_to(me.x, me.z, true);
    else pin(0, 0, 1, 2);
    g.step = to;
    hint(c, to == Step::menu || g.under >= 0 ? at().officer_hint : at().unit_hint);
}

void work_pin(const Cpu &c, std::uint32_t pressed, std::uint32_t repeated) {
    const std::uint32_t sent = ~ld16(here().pads + g.player * 0x1C0 - 0x38) & 0xF0u;  // the D-pad itself; the game's word says the same for the stick
    Guest q(c);
    float way[2];
    for (std::uint32_t i = 0; i < 2; ++i) {
        q.arg(0, g.player), q.arg(1, 2 + i);
        const float v = (static_cast<float>(q.call(here().stick) & 255) - 127.5f) / 127.5f;
        way[i] = std::fabs(v) < 0.3f ? 0.0f : std::copysign((std::fabs(v) - 0.3f) / 0.7f, v);
    }
    const bool stick = way[0] != 0 || way[1] != 0;
    if (g.kind == move) {  // a spot: the D-pad moves the pin as well
        if (!stick) way[0] = (sent & 0x20 ? 0.6f : 0.0f) - (sent & 0x80 ? 0.6f : 0.0f), way[1] = (sent & 0x40 ? 0.6f : 0.0f) - (sent & 0x10 ? 0.6f : 0.0f);
    } else if (!stick && repeated & sent && !g.targets.empty()) {
        const int n = static_cast<int>(g.targets.size()), by = repeated & sent & 0x60 ? 1 : n - 1;
        candidate(c, ((g.candidate < 0 ? (by == 1 ? n - 1 : 0) : g.candidate) + by) % n);
        g.x = target(g.candidate).x, g.z = target(g.candidate).z;
        sound(c, 0);
    }
    if (way[0] != 0 || way[1] != 0) {
        g.speed = std::min(g.speed + 0.25f, 6.0f);  // faster the longer it goes
        const std::uint32_t kMiddle = at().middle;
        const float half_x = ldf(kMiddle + 8) / 2, half_z = ldf(kMiddle + 12) / 2;
        g.x = std::clamp(g.x + way[0] * (1 + g.speed), ldf(kMiddle) - half_x, ldf(kMiddle) + half_x);
        g.z = std::clamp(g.z - way[1] * (1 + g.speed), ldf(kMiddle + 4) - half_z, ldf(kMiddle + 4) + half_z);
        int best = -1;
        float least = 35;
        for (std::size_t i = 0; i < g.targets.size(); ++i)
            if (const float d = std::hypot(g.targets[i].x - g.x, g.targets[i].z - g.z); d < least) least = d, best = static_cast<int>(i);
        if (best >= 0 && best != g.candidate) sound(c, 0);
        candidate(c, best);
    } else {
        g.speed = 0;
        if (g.candidate >= 0) g.x += (target(g.candidate).x - g.x) * 0.3f, g.z += (target(g.candidate).z - g.z) * 0.3f;  // let go near somebody: the pin goes on to him
    }
    g.shut = false;
    const bool gets_there = (g.kind == move || g.candidate >= 0) && way_there(c, g.x * 100, g.z * 100);
    g.allowed = gets_there;  // (whoever has no way at all wanders about where he is: DW2 MODE, a commander behind more than one gate)
    pin(g.x, g.z, 1.5f, 1), map_to(g.x, g.z, false);
    if (pressed & 0x1000) return sound(c, 4), end_picking(c, Step::menu);
    if (!(pressed & 0x4000)) return;
    if (!g.allowed) return sound(c, 7);
    Order o;
    o.squad = g.squad, o.kind = g.kind, o.x = g.x * 100, o.z = g.z * 100;
    if (g.candidate >= 0) o.target = target(g.candidate).squad;
    sound(c, 3), order(c, o), end_picking(c, Step::closed);
}

void work_menu(const Cpu &c, std::uint32_t pressed, std::uint32_t repeated) {
    const auto close = [&](std::uint32_t with) { sound(c, with), g.step = Step::closed, hint(c, g.under >= 0 ? at().officer_hint : at().unit_hint); };
    if (pressed & 0x1000) return close(4);
    if (pressed & 0x4000) {
        if (g.row < 3) return sound(c, 3), begin_picking(c, static_cast<Kind>(g.row + 1));
        if (find(g.squad) < 0) return sound(c, 7);
        Order o;
        o.squad = g.squad;
        order(c, o), close(3);
    } else if (repeated & 0x50) {
        g.row = (g.row + (repeated & 0x40 ? 1 : kRows - 1)) % kRows, sound(c, 0);
    }
}

// The word of the entry. The sheet of the menus (0x3BC0) has no COMMAND, but all its letters, in the other entries: C and O of the goals, M of the way back, A and N of the first entry, D of
// the bodyguards, all as high and at the same height in their fields of 32 lines. They stand where the game puts its word, in its brightness, and its own points at an empty dot
void menu_opens(const Cpu &c) {
    if (is_player(g.squad) || gone(g.squad)) return sound(c, 7);
    sound(c, 3), g.step = Step::menu, g.row = 0, hint(c, at().officer_hint);
}

struct Letter {
    int x, y, w;
};
constexpr Letter kWord[] = {{53, 72, 16}, {1, 72, 17}, {77, 328, 21}, {77, 328, 21}, {97, 232, 15}, {79, 232, 18}, {75, 472, 15}};
constexpr std::uint32_t kWordWide = 123;
constexpr std::uint64_t kEmpty = (106u * 16u + 8u) << 16 | 8u;
void word(draw::Packet &t, std::uint32_t entry) {
    const std::uint32_t at = entry + command::at().word, x = ld16(at + 0x20) + (128 - kWordWide) / 2 * 16, y0 = ld16(at + 0x22), y1 = ld16(at + 0x32), z = ld32(at + 0x24);
    if (ld16(at + 0x30) == ld16(at + 0x20)) return;
    st64(at + 0x18, kEmpty), st64(at + 0x28, kEmpty);
    std::uint32_t to = 0;
    for (const Letter &l : kWord) {
        draw::sprite(t, ld64(at), {l.x, l.y, l.w, 32}, {0, 0, l.w, 32}, 0x80, 0);
        st64(t.at - 40, ld64(at + 0x10));
        const auto corner = [&](std::uint32_t back, std::uint32_t across, std::uint32_t y) { st64(t.at - back, static_cast<std::uint64_t>(z) << 32 | y << 16 | (x + across * 16)); };
        corner(24, to, y0), corner(8, to + static_cast<std::uint32_t>(l.w), y1), to += static_cast<std::uint32_t>(l.w);
    }
}

// Our line of buttons for what one is at
std::uint32_t written(bool units) {
    const char *text = g.step == Step::menu      ? "\x1bMGSelect  \x1bMAEnter  \x1bMBBack"
                       : g.step == Step::picking ? (g.kind == move ? "\x1bMEMove Cursor  \x1bMAOrder  \x1bMBBack" : "\x1bMESelect Officer  \x1bMAOrder  \x1bMBBack")
                       : empires()               ? "\x1bMESelect Unit  \x1bMA" "Command  \x1bMBBack"
                       : units                   ? "\x1bMESelect Unit  \x1bMA" "Command  \x1bMDOfficers  \x1bMBBack"
                                                 : "\x1bMESelect Officer  \x1bMA" "Command  \x1bMBBack";
    std::uint32_t i = 0;
    for (; text[i]; ++i) st8(kText + i, static_cast<std::uint8_t>(text[i]));
    st8(kText + i, 0);
    return kText;
}
// Xtreme Legends asks for the text while it makes the line (help_text); Empires takes it from a table, and ours has a place of its own at that many steps from the table
void hint(const Cpu &c, std::uint32_t which) {
    if (empires()) st32(kLine, written(true)), which = (kLine - at().hints) / 4;
    Guest q(c);
    q.arg(0, which), q.arg(1, 0xFFFE), q.arg(2, 1), q.call(at().hint);
}

const Places kXlPlaces{
    .name = 0x142AE0, .play_sound = 0x19A800, .hint = 0x1B0660, .hints = 0x317B70, .unit_hint = 0x12, .officer_hint = 0x13, .pressed = 0x362D18, .repeated = 0x362D1C,
    .entry_count = 0x58AEA0, .entry_ids = 0x58AEA4, .resume = 9, .entries = 0x5CA470, .entry_size = 0x670, .entry_state = 0x660, .word = 0x508,
    .listed = 0x596784, .groups = 0x596734, .shown_side = 0x59678C, .shown_under = 0x596798, .under_squads = 0x5967AC,
    .pin = 0x6013E0, .camera = 0x6014B0, .middle = 0x601480, .moves = 0x601524, .from_above = 0x31CD80, .players = 0x46E4D0, .player_size = 0x1E2, .player_side = 0x19C,
    .commander = 0x145BF0, .is_player = 0x21E430, .shows = 0x225F50, .beats = 0x24C180, .many_under = 0x1458F0, .under = 0x1457B0, .wall = 0x166AA0, .gate = 0x166B30, .loop = ENTER(0x224E30), .picture = ENTER(0x21D330),
};
const Places kEmpiresPlaces{
    .name = 0x13FE50, .play_sound = 0x195850, .hint = 0x1AE710, .hints = 0x37AE30, .unit_hint = 10, .officer_hint = 10, .pressed = 0x3C86E0, .repeated = 0x3C86E4,
    .entry_count = 0x6116A0, .entry_ids = 0x6116A4, .resume = 8, .entries = 0x652480, .entry_size = 0xAD0, .entry_state = 0xAC0, .word = 0xA88,
    .listed = 0x61E004, .groups = 0x61DFB4, .shown_side = 0x61E00C, .shown_under = 0, .under_squads = 0,
    .pin = 0x689660, .camera = 0x689730, .middle = 0x689700, .moves = 0x6897A4, .from_above = 0x380010, .players = 0x4D7EE0, .player_size = 0x30, .player_side = 0x1F,
    .commander = 0x143DE0, .is_player = 0x21AC20, .shows = 0x223F90, .beats = 0x24AE00, .many_under = 0x143BD0, .under = 0x143AA0, .wall = 0x1642D0, .gate = 0x164350, .loop = kEmpiresLoop, .picture = kEmpiresPicture,
};

}  // namespace

// 0x224E30, the page UNIT INFO goes round: s4 the side whose list it is in, s3 the officer under a commander it is at while +0x110 of its stack is not 0, the places in both lists at +0x158;
// at +0xF0 the button that leads back, as the player's who opened it
std::uint32_t page(Cpu &c) {
    if (!on() || !in_the_pause()) return 0;
    constexpr std::uint32_t kPressed = 0x362D18, kRepeated = 0x362D1C;
    const std::uint32_t sp = c.r[29].w[0], about = ld32(sp + 0x10C), side = c.r[20].w[0];
    if (here_again()) g = {};
    if (ld32(about + 0x1C) || ld32(about + 0x24) || side > 1) return g = {}, 0;
    const std::uint32_t player = ld32(sp + 0xF0) >> 16 ? 1 : 0, pressed = ld32(kPressed) >> player * 16 & 0xFFFF, repeated = ld32(kRepeated) >> player * 16 & 0xFFFF;
    if (g.step == Step::closed) {
        const bool under = ld32(sp + 0x110) != 0;
        const std::uint32_t kUnderSquads = at().under_squads;
        g.player = player, g.side = side, g.at = static_cast<int>(ld32(sp + 0x158 + side * 4)), g.under = under ? static_cast<int>(c.r[19].w[0]) : -1;
        g.squad = under ? squad_at(side, ld32(kUnderSquads + c.r[19].w[0] * 4) & 0xFF) : commander(c, side, g.at);
        if (pressed & 0x8000 && !under) {  // what Cross was
            st32(kPressed, (ld32(kPressed) & ~(0xC000u << player * 16)) | 0x4000u << player * 16);
            return 0;
        }
        if (!(pressed & 0x4000) || side != ld8(at().players + player * at().player_size + at().player_side)) return 0;
        menu_opens(c);
    } else if (g.step == Step::menu) {
        work_menu(c, pressed, repeated);
    } else {
        work_pin(c, pressed, repeated);
    }
    c.r[31].sd[0] = static_cast<std::int32_t>(at().loop);
    return at().picture;
}
// Empires, 0x2237B8, the same: s4 the side, the places at +0xA8, fp what says that the page is over (+0x20, in v0 here). Only the first player has this page
std::uint32_t page_empires(Cpu &c) {
    if (!on() || !in_the_pause()) return 0;
    const std::uint32_t side = c.r[20].w[0], pressed = ld32(at().pressed) & 0xFFFF, repeated = ld32(at().repeated) & 0xFFFF;
    if (here_again()) {
        g = {};
        if (side < 2) hint(c, at().unit_hint);
    }
    if (ld32(c.r[30].w[0] + 0x20) || side > 1) return g = {}, 0;
    if (g.step == Step::closed) {
        g.side = side, g.at = static_cast<int>(ld32(c.r[29].w[0] + 0xA8 + side * 4)), g.squad = commander(c, side, g.at);
        if (!(pressed & 0x4000) || side != ld8(at().players + at().player_side)) return 0;
        menu_opens(c);
    } else if (g.step == Step::menu) {
        work_menu(c, pressed, repeated);
    } else {
        work_pin(c, pressed, repeated);
    }
    c.r[31].sd[0] = static_cast<std::int32_t>(at().loop);
    return at().picture;
}

// Empires, 0x22B3F8: the title of a page is written and about to be sent (fp its packet, 0x31 quadwords). UNIT INFO is the picture from 128, 72 on
std::uint32_t title_empires(Cpu &c) {
    const std::uint32_t at = c.r[30].w[0] + 0x2D0 + 8;
    if (!on() || !in_the_pause() || ld32(at + 0x18) != 0x04880808) return 0;
    constexpr std::uint32_t kX = 104, kY = 216, kWide = 152, kHigh = 36;  // its place on the sheet (kTitleSpot in dw4ce_empires_force.cpp)
    const auto corner = [](std::uint32_t x, std::uint32_t y) { return std::uint64_t{x * 16 + 8} | std::uint64_t{y * 16 + 8} << 16; };
    st64(at + 8, 0xAull | std::uint64_t{kX} << 4 | std::uint64_t{kX + kWide - 1} << 14 | std::uint64_t{kY} << 24 | std::uint64_t{kY + kHigh - 1} << 34);
    st64(at + 0x18, corner(kX, kY)), st64(at + 0x28, corner(kX + kWide, kY + kHigh));
    st16(at + 0x30, static_cast<std::uint16_t>(ld16(at + 0x20) + kWide * 16));
    return 0;
}

// 0x1ADF30, Empires 0x1ABAB0
void drawn(const Cpu &c) {
    g_since = std::min(g_since + 1, 100);
    // from the pictures of the pause only: who leaves it with Select and Start leaves its entries behind in the memory, and other menus come through here too
    const std::uint32_t from = c.r[31].w[0], begins = empires() ? 0x2190E0 : 0x21D330, ends = empires() ? 0x21AA40 : 0x21D4D0;
    if (!on() || from < begins || from >= ends || !in_the_pause()) return;
    g_paused = frame_count();
    const std::uint32_t mine = kPackets + (ld32(draw::kBuffer) & 1) * kPacketRoom;
    draw::Packet h(mine);
    for (std::uint32_t i = 0; !empires() && i < std::min(ld32(at().entry_count), 10u); ++i)
        if (const std::uint32_t entry = at().entries + i * at().entry_size; ld32(at().entry_ids + i * 4) == kOurs && ld32(entry + at().entry_state) != 6) word(h, entry);
    if (h.at > h.start + 16) pieces::put(c, h.start, h.close());
    if (g_since > 1 || ld32(at().shown_side) > 1) return;
    constexpr std::uint32_t kPlain = 0x808080, kBright = 0xE0E0E0, kGold = 0x40A0C0, kGrey = 0x505050;
    draw::Packet t(mine + 0x1800);
    if (g.step == Step::menu) {
        pause::window(c, mine + 0x800, kMenuX, kMenuY, kMenuWide, kRows * kRowHigh + 12);
        if (empires()) {  // the bar the lists of this page have
            Guest q(c);
            q.arg(0, mine + 0x1000), q.arg(1, 0x51), q.arg(2, 1), q.call(0x132FD0);
            q.arg(0, mine + 0x1010), q.call(0x150AE0);
            const int args[] = {static_cast<int>(mine + 0x1010), kMenuX + 6, kMenuY + 7 + g.row * kRowHigh, kZ, kMenuWide - 12, kRowHigh, 0x80, 0};
            for (int i = 0; i < 8; ++i) q.arg(i, static_cast<std::uint32_t>(args[i]));
            q.call(0x150BB0), pieces::put(c, mine + 0x1000, 0x52);
        }
        else pieces::glow(c, mine + 0x1000, kMenuX + 4, kMenuY + 5 + g.row * kRowHigh, kMenuWide - 8, kRowHigh, 0x80);
        static constexpr const char *kNames[kRows] = {"Attack Officer", "Defend Officer", "Move", "Cancel Order"};
        for (int i = 0; i < kRows; ++i) draw::text(t, kNames[i], kMenuX + 14, kMenuY + 7 + i * kRowHigh, 1000, 0x80, kZ, i == 3 && find(g.squad) < 0 ? kGrey : i == g.row ? kBright : kPlain);
    }
    // over his name: the order he has, or the one that is being given
    std::string line;
    std::uint32_t colour = kGold;
    if (g.step == Step::picking) {
        if (g.kind == move) line = g.allowed ? "Move here" : "No way there", colour = g.allowed ? kGold : kPlain;
        else if (g.candidate >= 0 && !g.allowed) line = "No way to " + name_of(c, target(g.candidate).squad), colour = kPlain;
        else if (line = g.kind == attack ? "Attack " : "Defend "; g.candidate >= 0) line += name_of(c, target(g.candidate).squad);
        else line += "whom?", colour = kPlain;
        line = name_of(c, g.squad) + ":  " + line;
        if (g.allowed && g.shut) line += " (gate shut)";
    } else if (const int i = find(g.squad); i >= 0) {
        line = in_words(c, load(static_cast<std::uint32_t>(i)));
    }
    if (!line.empty()) draw::line(t, line, 240, 269, empires() ? 216 : 240, 0x80, kDepth, colour);  // (up to the other list)
    if (t.at > mine + kPacketRoom) std::fprintf(stderr, "[command] no room: %u\n", t.at - mine);
    if (t.at > t.start + 16) pieces::put(c, t.start, t.close());
}

// 0x1B068C, its text in a3
bool help_text(Cpu &c) {
    if (!on() || empires()) return false;
    const std::uint32_t which = c.r[7].w[0], units = ld32(at().hints + at().unit_hint * 4);
    if ((which != units && which != ld32(at().hints + at().officer_hint * 4)) || !in_the_pause()) return false;
    c.r[7].sd[0] = written(which == units);
    return true;
}

// 0x1608D0, once a picture: the squads are about to think. Every eighth time ours are looked after
void every_picture(Cpu &c) {
    if (!on()) return;
    tests(c);
    const std::uint32_t n = count();
    if (!n) return;
    const std::uint32_t pictures = ld32(kHead + 8);
    const bool turn = (pictures & 7) == 0, swapped = ld32(kHead + 12) != 0;
    st32(kHead + 8, pictures + 1), st32(kHead + 12, 0);
    static const bool log = std::getenv("DW4_COMMAND_LOG") != nullptr;
    for (std::uint32_t i = n; i-- > 0;) {
        Order o = load(i);
        const std::uint32_t s = o.squad;
        if (swapped && o.flags & kGiven) {  // the stage has just looked at him and seen his own state
            if (const std::uint32_t now = ld8(s + kState); now != o.own_state) o.own_state = now, say(c, o, "the stage has other orders for him, for later");
            st8(s + kState, static_cast<std::uint8_t>(wanted_state(o))), store(i, o);
        }
        if (!turn && o.flags & kGiven) continue;
        if (gone(s)) {
            if (ld8(s + kPeople) && o.flags & kGiven) give_back(c, o);  // his men go on without him, by themselves
            say(c, o, "he has fallen"), drop(i);
            continue;
        }
        if (const std::uint32_t small = ld8(s + kSmall); small == 10 || small == 11) {
            say(c, o, "he leaves the field"), drop(i);
            continue;
        }
        if (o.kind != move && gone(o.target)) {
            if (o.flags & kGiven) give_back(c, o);
            say(c, o, "done, the other one has fallen"), drop(i);
            continue;
        }
        const float d = away(o);
        const Reach r = reach(o);
        bool again = !(o.flags & kGiven);
        if (again) {
            o.flags = d > r.near ? kHurries : 0;
        } else {
            // who else has changed his orders?
            if (const std::uint32_t now = ld8(s + kState); now != wanted_state(o)) o.own_state = now, again = true;
            if (const std::uint32_t now = ld32(s + kTarget); now != wanted_target(o)) o.own_target = now, again = true;
            if (const std::uint32_t is = ld32(s + kFlags) & (kPassive | kUntouched); is != (passive(o) ? kPassive : 0u)) o.own_flags = (o.own_flags & ~(kPassive | kUntouched)) | is, again = true;
            if (again && log) say(c, o, "somebody else gave him orders; ours again");
            const bool was = passive(o);
            if (o.kind == move && !(o.flags & kThere) && (d < 400 || (d < 1700 && o.still > 60))) o.flags |= kThere, o.flags &= ~kHurries, o.still = 0, say(c, o, "he is there and holds the spot");
            const bool hurries = o.flags & kHurries ? d > r.near : d > r.far;
            if (o.flags & kThere) o.flags = visited(o) ? o.flags | kVisited : o.flags & ~kVisited;
            if (hurries != ((o.flags & kHurries) != 0)) o.flags ^= kHurries, o.since = 0;
            if (hurries) {
                const std::uint32_t life = ld16(s + kLife);
                if (o.since) o.since -= std::min(o.since, 8u);
                else if (life + ld16(s + kMostLife) / 12 < o.life) o.since = kFights + kGoesOn, say(c, o, "he is attacked on the way and turns round");
                if (o.since <= kGoesOn && o.since) o.life = static_cast<std::uint16_t>(life);
            }
            if (!again && passive(o) != was) st32(s + kFlags, ld32(s + kFlags) ^ kPassive);
        }
        if (again) give(c, o, (o.flags & kGiven) != 0);
        // who does not get on without an enemy before him looks for the way anew. Out of sight the walk (+0x18) goes on over ground nobody can stand on, and his place follows behind it: as long
        // as the walk gets on nothing is done, or it would begin before that ground again and again (2027-01-02, Sun Jian before the rocks east of the castle, for two and a half minutes)
        const float x = ldf(s + kWalks), z = ldf(s + kWalks + 4);
        if (o.kind == move && !(o.flags & kThere) && d < 1700) ++o.still;
        else if (std::hypot(x - o.was_x, z - o.was_z) > 250 || d < 1500 || (!passive(o) && ld32(s) != wanted_target(o))) {
            if (o.flags & kWaits && std::hypot(x - o.was_x, z - o.was_z) > 250 && !before_a_gate(c, s)) waits(o, false), say(c, o, "no gate before him, he goes on");
            o.was_x = x, o.was_z = z, o.still = 0;
        } else if (++o.still > 20 && before_a_gate(c, s)) {
            o.still = 0;
            if (!(o.flags & kWaits)) waits(o, true), say(c, o, "waits before a gate that is shut");
        }
        else if (o.still > 20) say(c, o, "does not get on, once more"), give(c, o);
        store(i, o);
        if (log && (pictures & 127) == 0)
            std::fprintf(stderr, "[command] %llu: squad %u at %.0f %.0f, %.0f to go, order %u, state %u small %u flags %X, people %u life %u, fights %d given %d, cells %08X %08X, walks %.0f %.0f to %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), ld8(s + kNumber), static_cast<double>(x), static_cast<double>(z),
                         static_cast<double>(d), static_cast<unsigned>(o.kind), ld8(s + kState), ld8(s + kSmall), ld32(s + kFlags), ld8(s + kPeople), ld16(s + 0x3A), ld32(s) ? static_cast<int>((ld32(s) - here().squads) / kSquadSize) : -1, static_cast<int>((ld32(s + 4) - here().squads) / kSquadSize), ld32(s + 0x44), ld32(s + 0x48), static_cast<double>(ldf(s + 0x18)), static_cast<double>(ldf(s + 0x1C)), static_cast<double>(ldf(s + 0x20)), static_cast<double>(ldf(s + 0x24)));
    }
}

// 0x15FB90, a0 a squad: no more than some are let into one piece of land; whoever was sent is
std::uint32_t may_enter(Cpu &c) {
    if (!count() || find(c.r[4].w[0]) < 0) return 0;
    c.r[2].sd[0] = static_cast<std::int32_t>(force::where().may_enter);
    return c.r[31].w[0] | kReturn;
}

// 0x185240
void stage_orders(Cpu &) {
    const std::uint32_t n = count();
    if (!n || ld32(kHead + 12)) return;
    for (std::uint32_t i = 0; i < n; ++i)
        if (const Order o = load(i); o.flags & kGiven) st8(o.squad + kState, static_cast<std::uint8_t>(o.own_state));
    st32(kHead + 12, 1);
}

// 0x13E490: a battle is set up, a new one or one that goes on
void begins() {
    if (on()) set_count(0), st32(kHead + 8, 0), st32(kHead + 12, 0);
}
// 0x1680D0: a battle is written down to go on later
void saved(const Cpu &c) {
    for (std::uint32_t i = count(); i-- > 0;) {
        if (const Order o = load(i); o.flags & kGiven && !gone(o.squad)) give_back(c, o), say(c, o, "the battle is saved without it");
        drop(i);
    }
}
void forget() { g = {}; }

// Empires, between two pictures: while the pause is to be seen its word COMMAND is where the game looks for it, in the letters of the others (menu_emp.bin)
void every_frame() {
    static std::uint64_t sent_last = 0;
    if (!empires() || !on() || frame_count() - g_paused > 8 || !in_the_pause()) {  // (its entries stay in the memory after Select and Start, and other menus have pictures of theirs there)
        if (sent_last) std::fprintf(stderr, "[command] the word was sent until picture %llu\n", static_cast<unsigned long long>(std::exchange(sent_last, 0)));
        return;
    }
    for (std::uint32_t i = 0, sent = 0; i < std::min(ld32(at().entry_count), 10u); ++i)
        if (const std::uint32_t entry = at().entries + i * at().entry_size; ld32(at().entry_ids + i * 4) == kOurs && (ld32(entry + at().entry_state) != 6 || g_since < 3)) {
            if (!sent++) force::empires::words_sent(1), sent_last = frame_count();
            force::empires::words_entry(entry);
        }
}

}  // namespace dw4ce::command
