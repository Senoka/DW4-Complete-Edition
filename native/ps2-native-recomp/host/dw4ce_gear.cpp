// What the squads of BODYGUARD FORCE carry (in Xtreme Legends with WEAPON LOOT on as well; in Empires they have their levels, but no weapons and items): a weapon and up to five items for each TYPE of squad, by character,
// and a level from 1 to 20 for every hundred people its squads have beaten. The weapons lie in one store for all characters, of the items there is the best of each kind, in a file of its own beside the
// memory card (<card>.gear). docs/05d_BODYGUARD_GEAR.md has the rules the owner gave.
//
// Everybody on the field, soldiers too, is made by one routine of the game (0x1C6C50): values, weapon, the weapon's power on top. In the battle 0x1C7C50 works out
// attack and defence anew whenever the morale changes. So what a squad carries is added at the end of both:
//
//   created      0x1C70C0  somebody has been made: his weapon, how fast he is, and
//   worked_out   0x1C8110  attack, defence, and both against arrows
//   struck       0x1BC160  somebody was hit by somebody, and may have fallen by it: he counts for the squad
//   far_blow ... 0x1614E4  squads the player does not see fight in numbers only
//
// Swords, spears and pikes of soldiers have five models each in the game, and names.
#include "dw4ce_gear.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_files.hpp"
#include "dw4ce_force.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace dw4ce::gear {

using namespace ps2;
using loot::Bonus, loot::Weapon;

namespace {
constexpr std::uint32_t kTable = 0x362AB8, kRow = 16, kLevels = 11, kPower = 4, kAmounts = 0x318BE0, kRecords = 0x362678, kModels = 0x54F2A0, kModelFiles = 0x319410;
constexpr std::uint32_t kItem = 0x19A, kNothing = 0x21B, kWeaponOf = 0x15;
constexpr std::size_t kMostArms = 400;
enum Kind { life = 0, attack = 2, defence = 3, speed = 4, arrows = 6, shelter = 7, fortune = 10, kinds = kItemKinds };

constexpr Family kFamilies[kUnits] = {sword, spear, bow, pike, crossbow, bombs, spear, pike, sword, sword, charm, sword, sword, engine,  // and those of Samurai Warriors
                                       sword, spear, bow, spear, crossbow, sword, pike, pike, crossbow, sword, sword, sword, spear, sword, bombs, sword, bow, crossbow, engine};
constexpr const char *kFamilyNames[families] = {"Swords", "Spears", "Pikes", "Bows", "Crossbows", "Bombs", "Engines", "Charms"};
constexpr const char *kNames[families][5] = {{}, {}, {},
    {"Hunting Bow", "Horn Bow", "Eagle Bow", "Crescent Moon", "Sun Piercer"},
    {"Hand Crossbow", "War Crossbow", "Scorpion", "Locust Storm", "Thousand Stings"},
    {"Clay Bombs", "Iron Bombs", "Thunder Bombs", "Earthshaker", "Fallen Star"},
    {"Oil Burner", "Fire Belly", "Dragon Throat", "Furnace of Wrath", "Sun Dragon"},
    {"Paper Charm", "Jade Charm", "Spirit Seal", "Storm Seal", "Seal of Heaven"}};

struct Store {
    std::vector<Weapon> arms;
    std::array<std::uint8_t, kinds> best{}, fresh{};  // of each item one more than the best level that was found, 0 none; not looked at yet
    std::map<std::uint32_t, std::array<Kit, kUnits>> people;
    std::uint32_t next = 1;
} g;
std::string g_file;
bool g_unsaved = false;

struct Header {
    char mark[4] = {'D', 'W', '4', 'G'};
    std::uint32_t version = 1, arms = 0, items = kinds, people = 0, units = kUnits, next = 1, left = 0;
};
// Empires keeps its own: there a squad grows from one campaign to the next, and there are no weapons to be found
bool empires_runs() { return running() == Game::Empires; }
std::string path() { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + (empires_runs() ? ".empgear" : ".gear"); }

void load() {
    if (g_file == path() && !g_file.empty()) return;
    g_file = path(), g = {};
    std::FILE *f = g_file.empty() ? nullptr : (files::settle(), os::open(g_file, "rb"));
    if (!f) return;
    Header h;
    const auto read = [&](auto &to) { return std::fread(&to, sizeof to, 1, f) == 1; };
    if (read(h) && !std::memcmp(h.mark, "DW4G", 4) && h.version == 1 && h.arms <= 10000 && h.items == kinds && h.people <= 10000 && h.units <= 64) {
        Weapon w;
        Kit k;
        std::uint32_t who = 0;
        for (std::uint32_t n = 0; n < h.arms && read(w); ++n)
            if (w.kind >= kFirstKind && w.kind < kFirstKind + families && w.level < kLevels) g.arms.push_back(w);
        if (read(g.best) && read(g.fresh))
            for (std::uint8_t &b : g.best) b = std::min<std::uint8_t>(b, 20);
        for (std::uint32_t n = 0; n < h.people && read(who); ++n)
            for (std::uint32_t u = 0; u < h.units && read(k); ++u)
                if (u < kUnits) g.people[who][u] = k;
        g.next = h.next;
    }
    std::fclose(f);
    std::fprintf(stderr, "[gear] %u weapons and %u kinds of items for squads, %u people with squads of their own\n", static_cast<unsigned>(g.arms.size()), static_cast<unsigned>(std::count_if(g.best.begin(), g.best.end(), [](int b) { return b; })), static_cast<unsigned>(g.people.size()));
}
void save() {
    g_unsaved = false;
    if (path().empty()) return;
    Header h;
    h.arms = static_cast<std::uint32_t>(g.arms.size()), h.people = static_cast<std::uint32_t>(g.people.size()), h.next = g.next;
    std::vector<std::uint8_t> file;
    const auto write = [&](const auto &x) {
        const auto *b = reinterpret_cast<const std::uint8_t *>(&x);
        file.insert(file.end(), b, b + sizeof x);
    };
    write(h);
    for (const Weapon &w : g.arms) write(w);
    write(g.best), write(g.fresh);
    for (const auto &[who, all] : g.people) write(who), write(all);
    files::keep(path(), std::move(file));
}
Family family(const Weapon &w) { return static_cast<Family>(w.kind - kFirstKind); }
bool some_squad_has(std::uint32_t id) {
    for (const auto &[who, all] : g.people)
        for (const Kit &k : all)
            if (k.arm == id) return true;
    return false;
}

// ---------------------------------------------------------------- the squads in the battle
struct Worn {
    std::uint32_t squad = 0, who = 0;
    int unit = 0, level = 1;       // the level it had when the battle began
    bool manual = false, plain = false;  // the player has the manual for them; there is nothing else, WEAPON LOOT is off
    bool armed = false;
    Weapon arm;
    std::array<int, kinds> much{};  // of each item and bonus together
    std::uint32_t leader = 0xFFFF;  // the record of an officer who has a weapon out of the inventory of the characters
    Weapon his;
    bool lives = false;             // what that adds to his life has been added
};
std::vector<Worn> g_worn;
std::vector<std::uint8_t> g_plain;  // by character: the power of the weapon he has without one of ours
Worn *worn_by(std::uint32_t number) {
    if (g_worn.empty() || number >= people()) return nullptr;
    const std::uint32_t squad = ld32(member_record(number));
    for (Worn &w : g_worn)
        if (w.squad == squad) return &w;
    return nullptr;
}
std::uint32_t row_of(std::uint32_t item) { return ld32(kTable) + item * kRow; }

// Does he fight with what his kind of squad has? An officer who leads it has his own weapon
bool leads(const Worn &w, std::uint32_t at) { return w.leader != 0xFFFF && ld32(at + 0x19C) == w.leader; }
int his_bonus(const Worn &w, int kind) {
    int sum = 0;
    for (const Bonus &b : w.his.bonus)
        if (b.kind == kind) sum += amount(b.kind, b.level);
    return sum;
}
bool carries(const Worn &w, std::uint32_t at) {
    const std::uint32_t record = ld32(at + 0x19C), weapon = ld8(ld32(kRecords) + record * 24 + kWeaponOf);
    if (record < 300) return false;
    switch (kFamilies[w.unit]) {
    case sword: case charm: return weapon == 44;
    case spear: return weapon == 45;
    case pike: return weapon == 46;
    case bow: return weapon == 47;
    case crossbow: return weapon == 48;
    default: return weapon == 49;
    }
}
// Every level of a squad gives 3 in 100 more life, attack and defence (the owner, 2026-12-29)
// The manual gives 20 in 100 on top of that (the owner, 2027-01-01)
int share(const Worn &w, std::uint32_t of) { return (static_cast<int>(of) * ((100 + 3 * (w.level - 1)) * (w.manual ? 120 : 100) / 100 - 100) + 50) / 100; }
// What changes in the course of a battle. The game has just worked it out, with the power of the weapon he has
void strengthen(const Worn &w, std::uint32_t number) {
    const std::uint32_t at = character(number);
    const auto more = [&](std::uint32_t where, int much) { st8(at + where, static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(ld8(at + where)) + much, 1, 0xFA))); };
    int strong = w.much[attack];
    int hard = w.much[defence], shot = w.much[arrows], safe = w.much[shelter];
    for (const std::uint32_t where : {0x1E6u, 0x1E7u, 0x1E8u, 0x1E9u, 0x1EAu, 0x1EBu}) more(where, share(w, ld8(at + where)));  // of what the battle gives him
    if (leads(w, at)) {  // his weapon is one of the characters: its own power the game has added already
        strong += w.his.extra + his_bonus(w, attack), hard += his_bonus(w, defence), shot += his_bonus(w, arrows), safe += his_bonus(w, shelter);
        more(0x1EA, strong + his_bonus(w, 8)), more(0x1EB, hard + his_bonus(w, 9));
    } else if (w.armed && carries(w, at)) {
        strong += power(w.arm);
        // the game adds all the power of the weapon a soldier holds: only what his plain one has is to be left of that
        if (family(w.arm) <= pike) strong += static_cast<int>(number < g_plain.size() ? g_plain[number] : 0) - static_cast<int>(ld8(row_of(ld16(at + kItem)) + kPower));
    }
    more(0x1E6, strong), more(0x1E7, hard), more(0x1E8, strong + shot), more(0x1E9, hard + safe);
}
}  // namespace

bool on() { return complete_edition() && (empires_runs() ? settings().empires_force : running() == Game::Xl && settings().force && settings().loot); }
Family family_of(int unit) { return kFamilies[unit]; }
const char *family_name(Family f) { return kFamilyNames[f]; }
bool useful(int unit, int kind) {
    switch (kind) {
    case life: case attack: case defence: case shelter: case fortune: return true;
    case speed: return kFamilies[unit] != engine;
    case arrows: return kFamilies[unit] == bow || kFamilies[unit] == crossbow;
    default: return false;  // they have no Musou, do not jump and do not ride
    }
}
// How much stronger it makes a soldier: a quarter of what a character has of such a weapon, or six large squads win every battle by themselves; the machines have all
// of it (the owner, 2026-12-29). It comes on top of what they always have. Weapons that are not in the game are as strong as a sword
int power(const Weapon &w) {
    const int all = static_cast<int>(ld8(row_of((family(w) <= pike ? w.kind : kFirstKind) * kLevels + w.level) + kPower)) + w.extra;
    return family(w) == engine ? all : (all + 3) / 4;
}
Kit kit(std::uint32_t who, int unit) {
    load();
    const auto it = g.people.find(who);
    Kit k = it == g.people.end() ? Kit{} : it->second[static_cast<std::size_t>(unit)];
    if (static const char *test = std::getenv("DW4_GEAR_LEVEL"); test) k.kills = static_cast<std::uint32_t>(std::atoi(test) - 1) * kKillsForLevel;  // for tests: every squad has this level
    return k;
}
void wear(std::uint32_t who, int unit, const Kit &k) {
    load();
    auto &all = g.people[who];
    for (int u = 0; u < kUnits; ++u) {
        Kit &o = all[static_cast<std::size_t>(u)];
        if (u == unit) {
            o = k;
            continue;
        }
        if (k.arm && o.arm == k.arm) o.arm = 0;
    }
    save();
}
const std::vector<Weapon> &arms() { return load(), g.arms; }
int best(int kind) { return load(), static_cast<int>(g.best[static_cast<std::size_t>(kind)]) - 1; }
bool is_new(int kind) { return load(), g.fresh[static_cast<std::size_t>(kind)] != 0; }
void seen_item(int kind) {
    if (g.fresh[static_cast<std::size_t>(kind)]) g.fresh[static_cast<std::size_t>(kind)] = 0, g_unsaved = true;
}
const Weapon *arm(std::uint32_t id) {
    load();
    for (const Weapon &w : g.arms)
        if (id && w.id == id) return &w;
    return nullptr;
}
bool carried(std::uint32_t id) { return load(), some_squad_has(id); }
// As with the weapons of the characters. Only a quarter of the iron counts for soldiers, so as much of it goes over as they notice
Weapon joined(const Weapon &base, const Weapon &fed, int from, int to) {
    Weapon w = base;
    if (loot::bonus_count(fed)) loot::put_bonus(w, fed.bonus[from], to);
    else
        while (w.extra < loot::kMostExtra && power(w) == power(base)) ++w.extra;
    w.is_new = 0;
    return w;
}
void join(const Cpu &c, std::uint32_t base, std::uint32_t fed, int from, int to) {
    const Weapon *b = arm(base), *f = arm(fed);
    if (!b || !f) return;
    const Weapon w = joined(*b, *f, from, to);
    std::erase_if(g.arms, [&](const Weapon &x) { return x.id == fed; });
    for (Weapon &x : g.arms)
        if (x.id == base) x = w;
    loot::changed(), save();
    std::fprintf(stderr, "[gear] combined: %s level %u, power +%d, %d bonuses\n", name(c, w).c_str(), w.level + 1u, power(w), loot::bonus_count(w));
}
void discard(const Cpu &c, std::uint32_t id) {
    const Weapon *w = arm(id);
    if (!w || some_squad_has(id)) return;
    std::fprintf(stderr, "[gear] thrown away: %s level %u\n", name(c, *w).c_str(), w->level + 1u);
    std::erase_if(g.arms, [&](const Weapon &x) { return x.id == id; });
    save();
}
void seen(std::uint32_t id) {
    for (Weapon &w : g.arms)
        if (w.id == id && w.is_new) w.is_new = 0, g_unsaved = true;
}
std::string name(const Cpu &c, const Weapon &w) {
    const int tier = w.level == 10 ? 4 : w.level / 3;
    if (family(w) > pike) return kNames[family(w)][tier];
    Guest call(c);
    call.arg(0, w.kind), call.arg(1, static_cast<std::uint32_t>(tier));
    std::string s;
    for (std::uint32_t at = call.call(0x145CF0); at && s.size() < 40 && ld8(at); ++at) s += static_cast<char>(ld8(at));
    return s;
}
int amount(int kind, int level) { return static_cast<int>(ld8(kAmounts + static_cast<std::uint32_t>(kind) * 20 + static_cast<std::uint32_t>(level))); }
std::string effect(int kind, int level) {
    const std::string much = "+" + std::to_string(amount(kind, level));
    switch (kind) {
    case life: return "Life " + much;
    case attack: return "Attack " + much;
    case defence: return "Defense " + much;
    case speed: return "Speed " + much;
    case arrows: return "Attack with arrows " + much;
    case shelter: return "Defense against arrows " + much;
    case fortune: return "Officers leave better things.";
    default: return "";
    }
}

// ---------------------------------------------------------------- the pictures

namespace {
constexpr std::uint32_t kPictures = 0x4844C0, kPictureSize = 0x150, kBuffer = 0x140, kPictureOf = 0x144, kOwnPictures = 0x1000, kEach = 0x4000;
std::vector<std::uint8_t> g_pictures;  // armpics.bin (mods/build_armpics.py): the bow, the crossbow and the bomb of the soldiers
}
std::uint32_t picture_of(std::uint8_t kind, std::uint8_t level) {
    if (kind < kFirstKind + bow || kind >= dw5::kFirstKind) return kind * 5u + (level == 10 ? 4u : level / 3u);
    const int f = kind - kFirstKind;
    return f == charm ? kFirstKind * 5u : f == engine ? kNoPicture : kOwnPictures + static_cast<std::uint32_t>(f - bow);  // a sorcerer holds a sword
}
bool picture_there(std::uint32_t player, std::uint32_t picture) { return picture != kNoPicture && ld32(kPictures + player * kPictureSize + kPictureOf) == picture; }
bool picture_wanted(const Cpu &c, std::uint32_t player, std::uint32_t picture, std::uint32_t &kind, std::uint32_t &tier) {
    if (picture == kNoPicture || picture_there(player, picture)) return false;
    if (picture < kOwnPictures) return kind = picture / 5, tier = picture % 5, true;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (std::FILE *f = os::open(g_options.game_dir + "/armpics.bin", "rb")) {
            g_pictures.resize(16 + 3 * kEach);
            const std::size_t n = std::fread(g_pictures.data(), 1, g_pictures.size(), f);
            std::fclose(f);
            if (n != g_pictures.size() || std::memcmp(g_pictures.data(), "DW4P", 4)) g_pictures.clear();
        }
        if (g_pictures.empty()) std::fprintf(stderr, "[gear] no armpics.bin in %s\n", g_options.game_dir.c_str());
    }
    const std::uint32_t slot = kPictures + player * kPictureSize, to = ld32(slot + kBuffer);
    if (g_pictures.empty() || !to) return false;
    for (std::uint32_t i = 0; i < kEach; i += 4) {
        std::uint32_t v;
        std::memcpy(&v, g_pictures.data() + 16 + (picture - kOwnPictures) * kEach + i, 4), st32(to + i, v);
    }
    Guest call(c);
    call.arg(0, slot), call.arg(1, to), call.arg(2, 0x2F00), call.arg(3, 0x3CC0), call.call(0x133240);
    st32(slot + kPictureOf, picture);
    return false;
}

// ---------------------------------------------------------------- what officers leave for them

// The better the harder the battle is, as with the weapons of the characters. The 4th and 5th weapons are among them without RARE WEAPON LOOT too
Weapon roll_arm(double luck, bool famous) {
    const double hard = loot::hardness() + (famous ? 0.5 : 0) + luck / 50;
    Weapon w;
    int f = static_cast<int>(loot::chance() * families);
    // one of the kinds the squads of this battle carry, each as likely as the other
    std::vector<int> here;
    for (const Worn &x : g_worn)
        if (std::find(here.begin(), here.end(), kFamilies[x.unit]) == here.end()) here.push_back(kFamilies[x.unit]);
    if (!here.empty()) f = here[std::min(static_cast<std::size_t>(loot::chance() * static_cast<double>(here.size())), here.size() - 1)];
    w.kind = static_cast<std::uint8_t>(kFirstKind + std::min<int>(f, families - 1));
    const double rare = hard * hard * hard / 343, one = loot::chance();
    if (one < rare * 0.04) w.level = 10;
    else if (one < rare * 0.12) w.level = 9;
    else w.level = static_cast<std::uint8_t>(loot::around(0.4 + hard * 1.05, 1.3, 0, 8));
    int count = w.level == 10 ? 4 : w.level == 9 ? 3 : 0;
    for (int i = 0; i < 3 && w.level < 9; ++i) count += loot::chance() < 0.25 + hard * 0.07;
    int unit = 0;
    while (unit < kUnits - 1 && kFamilies[unit] != family(w)) ++unit;
    for (int n = 0, tries = 0; n < count && tries < 100; ++tries) {
        const int kind = std::min(static_cast<int>(loot::chance() * kinds), kinds - 1);
        if (!useful(unit, kind) || std::any_of(std::begin(w.bonus), std::end(w.bonus), [&](const Bonus &b) { return b.kind == kind; })) continue;
        w.bonus[n++] = {static_cast<std::uint8_t>(kind), static_cast<std::uint8_t>(loot::around((w.level >= 9 ? 5 : 1.5) + hard * 1.7, 3, 0, 19))};
    }
    w.extra = static_cast<std::uint8_t>(loot::around(hard * 0.35, 1.2, 0, 5));
    return w;
}
// Its level is thrown by the game's own two routines, as for the items a character finds
Item roll_item(const Cpu &c, double luck) {
    static constexpr std::uint8_t kGood[] = {life, attack, defence, speed, arrows, shelter, fortune};
    Item i;
    i.kind = kGood[std::min<std::size_t>(static_cast<std::size_t>(loot::chance() * std::size(kGood)), std::size(kGood) - 1)];
    Guest call(c);
    call.arg(0, static_cast<std::uint32_t>(std::min(loot::hardness(), 4))), call.arg(1, static_cast<std::uint32_t>(std::clamp(luck, 0.0, 50.0)));
    const std::uint32_t grade = std::min<std::uint32_t>(call.call(0x1B9F00), 3);
    call.arg(0, grade);
    i.level = static_cast<std::uint8_t>(std::min<std::uint32_t>(call.call(0x1B9E90) & 0xFF, 19));
    return i;
}
void take(const Cpu &c, Weapon w, const char *how) {
    load();
    w.id = g.next++, w.is_new = 1;
    if (g.arms.size() >= kMostArms) {  // the weakest of those nobody has makes room
        auto worst = g.arms.end();
        for (auto it = g.arms.begin(); it != g.arms.end(); ++it)
            if (!some_squad_has(it->id) && (worst == g.arms.end() || it->worth() < worst->worth())) worst = it;
        if (worst != g.arms.end()) g.arms.erase(worst);
    }
    g.arms.push_back(w);
    loot::Lines lines = {{"For", kFamilyNames[family(w)]}, {"Power", "+" + std::to_string(power(w))}};
    for (const Bonus &b : w.bonus)
        if (b.kind < kinds) lines.push_back({loot::bonus_name(c, b), "Lv" + std::to_string(b.level + 1)});
    loot::note(name(c, w), "Lv" + std::to_string(w.level + 1), w.worth(), w.level >= 9, lines);
    std::fprintf(stderr, "[gear] %s %s Lv%d +%d\n", how, name(c, w).c_str(), w.level + 1, w.extra);
    save();
}
// As the game does it with the items of the characters (0x622AB0, 0x13D820): there is one of each kind, a better one takes its place, and one that is no better is
// worth nothing. So whoever carries that kind has the better one at once
void take(const Cpu &c, Item i, const char *how) {
    load();
    std::uint8_t &b = g.best[i.kind];
    const std::string what = loot::bonus_name(c, {i.kind, i.level});
    const bool better = i.level + 1 > b;
    loot::Lines lines = {{"For", "Squads"}, {effect(i.kind, i.level), ""}};
    if (better && b) lines.push_back({"Better than before", "Lv" + std::to_string(b)});
    if (!better) lines.push_back({"You have a good one", "Lv" + std::to_string(b)});
    loot::note(what, "Lv" + std::to_string(i.level + 1), i.level * 10 + (better ? 100 : 0), better && i.level >= 15, lines);
    std::fprintf(stderr, "[gear] %s %s Lv%d, for squads%s\n", how, what.c_str(), i.level + 1, better ? "" : ": no better than the one there is");
    if (better) b = static_cast<std::uint8_t>(i.level + 1), g.fresh[i.kind] = 1, save();
}

// ---------------------------------------------------------------- the battle

bool g_items = true;
void allow_items(bool yes) {
    g_items = yes;
    if (!yes) std::fprintf(stderr, "[gear] a stage without items: the squads have none either\n");
}
void undress() { g_worn.clear(); }
int dress(std::uint32_t squad, std::uint32_t who, int unit, bool manual) {
    if (!on() && !manual) return 0;
    if (!on()) {
        Worn w;
        w.squad = squad, w.who = who, w.unit = unit, w.manual = w.plain = true;
        g_worn.push_back(w);
        return 0;
    }
    const Kit k = kit(who, unit);
    Worn w;
    w.squad = squad, w.who = who, w.unit = unit, w.level = k.level(), w.manual = manual;
    static const char *test = std::getenv("DW4_GEAR");  // <level of the weapon>:<level of the items>, both from 0 on, for tests: every squad has all that is of use to it
    int arm_level = -1, item_level = -1;
    if (test) std::sscanf(test, "%d:%d", &arm_level, &item_level);
    if (const Weapon *a = arm(k.arm); a && family(*a) == kFamilies[unit]) w.armed = true, w.arm = *a;
    if (arm_level >= 0) w.armed = true, w.arm = {}, w.arm.kind = static_cast<std::uint8_t>(kFirstKind + kFamilies[unit]), w.arm.level = static_cast<std::uint8_t>(arm_level);
    if (w.armed)
        for (const Bonus &b : w.arm.bonus)
            if (b.kind < kinds) w.much[b.kind] += b.kind == attack && kFamilies[unit] != engine ? (amount(b.kind, b.level) + 3) / 4 : amount(b.kind, b.level);
    for (int i = 0; i < k.places() && g_items; ++i)
        if (const int kind = k.item[static_cast<std::size_t>(i)] - 1; kind >= 0 && kind < kinds && best(kind) >= 0 && useful(unit, kind)) w.much[static_cast<std::size_t>(kind)] += amount(kind, best(kind));
    for (int i = 0; i < kinds && item_level >= 0 && g_items; ++i) w.much[static_cast<std::size_t>(i)] = useful(unit, i) ? amount(i, item_level) : 0;
    g_worn.push_back(w);
    std::fprintf(stderr, "[gear] squad type %d, level %d (%u beaten): weapon %s level %d +%d; life %d, attack %d, defence %d, speed %d, arrows %d and %d, luck %d\n", unit, w.level, k.kills, w.armed ? kFamilyNames[family(w.arm)] : "none",
                 w.armed ? w.arm.level + 1 : 0, w.arm.extra, w.much[life], w.much[attack], w.much[defence], w.much[speed], w.much[arrows], w.much[shelter], w.much[fortune]);
    return w.much[life];
}
int by_level(std::uint32_t squad, int of) {
    for (const Worn &w : g_worn)
        if (w.squad == squad) return share(w, static_cast<std::uint32_t>(std::max(of, 0)));
    return 0;
}
void lead(std::uint32_t squad, std::uint32_t record, const Weapon &w) {
    for (Worn &o : g_worn)
        if (o.squad == squad) o.leader = record, o.his = w;
    std::fprintf(stderr, "[gear] record %u leads a squad with a weapon of the characters: kind %u level %u +%u\n", record, w.kind, w.level + 1u, w.extra);
}
// The life of a squad's leader stands in the squad itself, and in the sum of all: 0x36 now, 0x38 the most, 0x3A all, 0x3C the most
void first_picture() {
    for (Worn &w : g_worn) {
        if (w.leader == 0xFFFF || w.lives) continue;
        w.lives = true;
        const int more = std::min<int>(his_bonus(w, life), 400 - static_cast<int>(ld16(w.squad + 0x38)));
        for (const std::uint32_t at : {0x36u, 0x38u, 0x3Au, 0x3Cu})
            if (more > 0 && ld8(w.squad + 0x50)) st16(w.squad + at, static_cast<std::uint16_t>(ld16(w.squad + at) + more));
    }
}
double luck() {
    int much = 0;
    for (const Worn &w : g_worn) much = std::max(much, w.much[fortune] + his_bonus(w, fortune));
    return much;
}

// Behind 0x1C9318, which loads the weapons of everybody who leads a squad: the models of the better ones
void models_wanted(const Cpu &c) {
    Guest call(c);
    const auto need = [&](std::uint32_t model) {
        const std::uint32_t at = kModels + model * 0x80 + 8;
        if (model == 0xFF || ld32(at)) return;
        call.arg(0, ld16(kModelFiles + model * 2));
        if (const std::uint32_t there = call.call(0x130140)) st32(at, there), std::fprintf(stderr, "[gear] the model %u of a weapon is loaded as well\n", model);
        else std::fprintf(stderr, "[gear] the model %u of a weapon could not be loaded\n", model);
    };
    for (const Worn &w : g_worn) {
        if (w.armed && family(w.arm) <= pike) need(ld8(row_of(w.arm.kind * kLevels + w.arm.level) + 1));
        for (std::uint32_t side = 0; side < 2 && w.leader != 0xFFFF && !dw5::samurai_kind(w.his.kind); ++side) need(ld8(row_of(w.his.kind * kLevels + w.his.level) + side));
    }
}

// 0x1C70C0: the character s3 has been made
std::uint32_t created(Cpu &c) {
    const std::uint32_t number = c.r[19].w[0];
    const Worn *w = worn_by(number);
    static const bool others = std::getenv("DW4_GEAR_LOG") != nullptr;
    if (const std::uint32_t o = character(number); others && !w) std::fprintf(stderr, "[other] record %u: attack %u, defence %u, life %u\n", ld32(o + 0x19C), ld8(o + 0x1E6) + 0u, ld8(o + 0x1E7) + 0u, ld16(o + 0x1DC) + 0u);
    if (!w) return 0;
    const std::uint32_t at = character(number);
    const bool leader = leads(*w, at);
    if (leader || (w->armed && family(w->arm) <= pike && carries(*w, at))) {
        if (g_plain.size() < people()) g_plain.resize(people());
        const std::uint32_t was = ld16(at + kItem), is = leader ? w->his.kind * kLevels + w->his.level : w->arm.kind * kLevels + w->arm.level;
        const int had = was == kNothing ? 0 : static_cast<int>(ld8(row_of(was) + kPower));
        g_plain[number] = static_cast<std::uint8_t>(had);
        st8(at + 0x1E6, static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(ld8(at + 0x1E6)) - had + static_cast<int>(ld8(row_of(is) + kPower)), 1, 0xFA)));
        st16(at + kItem, static_cast<std::uint16_t>(is));
        for (const Bonus &b : w->his.bonus) {  // Musou, speed, jump, luck, what fills the Musou bar, what it does: by the game's own routine. The others are ours, in `strengthen`
            if (!leader || b.kind >= kinds || b.kind == life || b.kind == attack || b.kind == defence || (b.kind >= arrows && b.kind <= 9)) continue;
            Guest g_(c);
            g_.arg(0, number), g_.arg(1, b.kind), g_.arg(2, b.level), g_.call(0x1B9240);
        }
    }
    strengthen(*w, number);
    const auto faster = [&](std::uint32_t where, float much, float most) {
        const float now = std::bit_cast<float>(ld32(at + where));
        st32(at + where, std::bit_cast<std::uint32_t>(std::max(now, std::min(now + much, most))));
    };
    faster(0x1EC, static_cast<float>(w->much[speed]) * 0.1f, 16), faster(0x1F0, static_cast<float>(w->much[speed]) * 0.07f, 11.4f);
    static const bool log = std::getenv("DW4_GEAR_LOG") != nullptr;
    if (log) std::fprintf(stderr, "[gear] %llu: character %u of squad type %d (record %u): weapon %u, attack %u, defence %u, arrows %u %u, life %u, speed %.1f\n", static_cast<unsigned long long>(frame_count()), number, w->unit, ld32(at + 0x19C),
                          static_cast<unsigned>(ld16(at + kItem)), static_cast<unsigned>(ld8(at + 0x1E6)), static_cast<unsigned>(ld8(at + 0x1E7)), static_cast<unsigned>(ld8(at + 0x1E8)), static_cast<unsigned>(ld8(at + 0x1E9)),
                          static_cast<unsigned>(ld16(at + 0x1DC)), static_cast<double>(std::bit_cast<float>(ld32(at + 0x1EC))));
    return 0;
}
// 0x1C8110: attack and defence have been worked out anew, s2 is 0x1DC behind the beginning of the character
std::uint32_t worked_out(Cpu &c) {
    if (g_worn.empty()) return 0;
    const std::uint32_t at = c.r[18].w[0] - 0x1DC, first = character(0);
    if (at < first || (at - first) % here().character_size) return 0;
    if (const std::uint32_t number = (at - first) / here().character_size; const Worn *w = worn_by(number)) strengthen(*w, number);
    return 0;
}
static void beaten(Worn &w, std::uint32_t how_many) {
    if (w.plain) return;
    load();
    Kit &k = g.people[w.who][static_cast<std::size_t>(w.unit)];
    const int was = k.level();
    k.kills += how_many, g_unsaved = true;
    static const bool log = std::getenv("DW4_GEAR_LOG") != nullptr;
    if (log) std::fprintf(stderr, "[gear] %llu: squad type %d has beaten %u\n", static_cast<unsigned long long>(frame_count()), w.unit, k.kills);
    w.level = k.level();
    if (k.level() != was) std::fprintf(stderr, "[gear] %llu: squad type %d is level %d now\n", static_cast<unsigned long long>(frame_count()), w.unit, k.level()), save();
    else if (k.kills / 10 != (k.kills - how_many) / 10) save();
}
static Worn *worn_at(std::uint32_t squad) {
    for (Worn &w : g_worn)
        if (w.squad == squad) return &w;
    return nullptr;
}
// 0x1BC160: s4 has hit s3, s6: he fell by it
std::uint32_t struck(Cpu &c) { return met(c.r[20].w[0], c.r[19].w[0], c.r[22].w[0] != 0), 0; }
void met(std::uint32_t by, std::uint32_t whom, bool fell) {
    if (by == 0xFF) return;
    force::hit(by, whom, fell);
    if (g_worn.empty() || !fell) return;
    if (Worn *w = worn_by(by); w && !worn_by(whom)) beaten(*w, 1);
}
// Out of sight of the player two squads fight in numbers (0x161470), once in thirty times: the one at s2 hurts the one at s1 by v0. With what they carry that is more,
// or less: attack and defence count twice in the game's own sum
std::uint32_t far_blow(Cpu &c) { return far_met(c, c.r[18].w[0], c.r[17].w[0]), 0; }
void far_met(Cpu &c, std::uint32_t attacker, std::uint32_t other) {
    if (g_worn.empty()) return;
    double much = c.r[2].w[0];
    const auto by = [](std::uint32_t squad, std::uint32_t at, int more) {
        const double now = std::max<int>(static_cast<int>(ld8(squad + at)), 1);
        return (now + more) / now * ((now + more) / now);
    };
    if (const Worn *w = worn_at(attacker)) much *= by(w->squad, 0x51, w->much[attack] + share(*w, ld8(w->squad + 0x51)) + (w->armed ? power(w->arm) : 0));
    if (const Worn *w = worn_at(other)) much /= by(w->squad, 0x52, w->much[defence] + share(*w, ld8(w->squad + 0x52)));
    c.r[2].sd[0] = std::clamp(static_cast<int>(much), 1, 3000);
}
// 0x161508: s3 people of the other squad have fallen by that; 0x161630: its leader has
void far_fell(std::uint32_t squad, std::uint32_t many) {
    if (Worn *w = worn_at(squad); w && many && many < 64) beaten(*w, many);
}
std::uint32_t far_beaten(Cpu &c) { return far_fell(c.r[18].w[0], c.r[19].w[0]), 0; }
std::uint32_t far_leader(Cpu &c) { return far_fell(c.r[18].w[0], 1), 0; }
// What the squads have done is told on the page behind a battle that was won
// DW4_GEAR_GIVE=<how many of each>:<beaten so far>, for tests
void give(const Cpu &c, std::uint32_t who) {
    static const char *test = std::getenv("DW4_GEAR_GIVE");
    static bool done = false;
    if (!test || done || !on()) return;
    done = true, load();
    int many = 0;
    unsigned kills = 0;
    std::sscanf(test, "%d:%u", &many, &kills);
    for (int i = 0; i < many; ++i) take(c, roll_arm(0, i % 3 == 0), "given:"), take(c, roll_item(c, 25), "given:");
    for (Kit &k : g.people[who]) k.kills = kills;
    save();
}
void battle_over() {
    if (static const char *test = std::getenv("DW4_GEAR_KILLS"); test)  // for tests: every squad has beaten so many more
        for (Worn &w : g_worn) beaten(w, static_cast<std::uint32_t>(std::atoi(test)));
    std::vector<std::pair<std::uint32_t, int>> told;
    for (Worn &w : g_worn) {
        if (w.plain) continue;
        const Kit k = kit(w.who, w.unit);
        const std::pair<std::uint32_t, int> this_one{w.who, w.unit};
        const int was = w.level;
        w.level = k.level();
        if (k.level() == was || std::find(told.begin(), told.end(), this_one) != told.end()) continue;
        told.push_back(this_one);
        const bool more = k.places() > 1 + was / 5;
        loot::note_squad(force::unit_name(w.unit), k.level(), more, k.kills, k.places());
    }
    if (g_unsaved) save();
}
void forget() {
    if (g_unsaved) save();
    g_worn.clear();
}

}  // namespace dw4ce::gear
