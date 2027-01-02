// Characters of Dynasty Warriors 5 and of Samurai Warriors, a test project: more officers for Xtreme Legends, each with a body, a weapon and moves of his own. Each is one
// file beside the game, dw5_42.bin (Cao Pi) to dw5_47.bin (Zuo Ci), made by mods/build_dw5.py, and sw1_00.bin (Yukimura) to sw1_18.bin (Ina), made by mods/build_sw1.py;
// whose file is missing is not there.
//
// Nothing of the game is replaced. They have numbers behind the ends of the game's tables, and where a table has no room behind it the game is shown a copy of it in
// memory nobody uses (kOurs on), with their rows added: the records of all officers, the values of the weapons, what attacks throw. Their bodies and how hair and clothes
// swing have rows behind the figures of the officer editor (kinds::kRows, kSwing), their moves the two rows of styles that are in the game, empty, and that nobody uses:
// one for each player. Everything else is a question a hook here answers for them alone. With none of the files, or with dw5_officers = 0 and samurai = 0 in the settings, none of this
// happens.
//
// Their weapons: the game keeps a pointer to the model in each hand for everybody it draws, so theirs have a place in our memory as well.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw5.hpp"
#include "dw4ce_loot.hpp"
#include "dw4ce_swlead.hpp"
#include "dw4ce_swfx.hpp"
#include "dw4ce_swmoves.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_empires_samurai.hpp"
#include "dw4ce_guest_where.hpp"

#include "ps2/disc.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#define ENTER(address) address##u  // an address in the middle of a routine that a hook goes on from (see dw4ce.cpp)

namespace dw4ce::dw5 {

using namespace ps2;

namespace {

constexpr std::uint32_t kReturn = 1u, kMagic = 0x4D355744, kVersion = 13, kNobody = ~0u;
// Where theirs begin, and how many numbers each has
constexpr std::uint32_t kFirstMan = 42, kBody = 78, kKind = 50, kFirstFile = 0x7800, kSectors = 0xF80000, kSectorsEach = 0x2000, kFirstThrown = 0x40, kMostThrown = 16;
// Files the game asks for by their number: 96 of each of DW5's, 64 of each of the others; recordings may follow behind those. What they throw: DW5's have 16 numbers each, the
// others 32 for each of the two players, whoever that plays
constexpr std::uint32_t kFilesOfDw5 = 96, kFilesOfSw1 = 64, kMostFiles = 192, kAllFiles = kOfDw5 * kFilesOfDw5 + kOfSw1 * kFilesOfSw1, kPlayerThrown = 0xA0, kPlayerThrows = 32;
constexpr std::uint32_t files_from(std::uint32_t k) { return k < kOfDw5 ? k * kFilesOfDw5 : kOfDw5 * kFilesOfDw5 + (k - kOfDw5) * kFilesOfSw1; }
constexpr std::uint32_t numbered(std::uint32_t k) { return k < kOfDw5 ? kFilesOfDw5 : kFilesOfSw1; }
constexpr std::uint32_t kFirstLine = 9500, kLinesEach = 64, kPlayerLine = kFirstLine + kOfDw5 * kLinesEach, kPlayerLines = 48;  // the lines of the others by the player, as what they throw
constexpr std::uint32_t kStyle[2] = {66, 67};  // 67 is what everybody in a scene has: only for a second one of them at the same time
constexpr std::uint8_t kVoice = 42;  // in the place of the edited man's voice or the woman's, as Empires' four voices are

const guests::Where &game() { return guests::at(); }
bool empires() { return running() == Game::Empires; }
constexpr std::uint32_t kRecordCount = 0x36267C, kRecordSize = 24, kGameRecords = 545, kMostRecords = kRecord + kMen;  // (the size is that of XL and of the files)
constexpr std::uint32_t kRecordVoice = 3, kRecordBody = 4, kRecordStyle = 6;
constexpr std::uint32_t kItemSize = 16, kLevels = 11, kGameItems = kKind * kLevels;
constexpr std::uint32_t kPlayers = 0x46E4D0, kPlayerSize = 482, kPlayerInBattle = 0x198, kPlayersHere = 0x3626CC, kLookOf = 0x46EEA9;
constexpr std::uint32_t kStyleSize = 20;
constexpr std::uint32_t kGameThrown = 63, kThrownSize = 48;  // what attacks throw
constexpr std::uint32_t kLines = 48, kTextRoom = 4096, kWeaponNames = 5, kWeaponName = 24;

// our memory
constexpr std::uint32_t kOurs = own::kGuests.at, kStarted = kOurs + 0x300, kMore = kOurs + 0x30000;
constexpr std::uint32_t kNames = kMore, kNameSize = 16, kGained = kMore + 0x200, kGainedPlace = 64, kGainedSize = 24, kCostumes = kMore + 0x900;
constexpr std::uint32_t kWeapons = kOurs + 0x400, kWeaponPlace = 0x300, kBlock = 0x80;  // two places: the block of the model in the right hand, in the left; then:
constexpr std::uint32_t kThird = 0x180, kBack = 0x200, kBackPicture = 0x280, kJoints = 0x284;  // the block of the third, of what is on the back, its picture while it is loaded, the file of his weapon's joints
constexpr std::uint32_t kBoxes = 0x100, kPicture = 0x140, kWhose = 0x144, kWhich = 0x148;  // their boxes, the picture while it is loaded, whose they are (1 on, 0 nobody's), which of the four
constexpr std::uint32_t kDrawnSize = 0x40;  // what is drawn of everybody (drawing_records()): +10 his bones, 90 each
constexpr std::uint32_t kPointer = 8, kParts = 12;                                       // of a block: its file, and what the game makes of it
constexpr std::uint32_t kAllRecords = kOurs + 0x1000, kAllItems = kMore + 0x1000, kAllThrown = kOurs + 0x7000, kFilesAt = kMore + 0x5000, kFlying = kOurs + 0xB000, kFlyingEnd = kOurs + 0xF000, kCords = kFlyingEnd, kCordRoom = 0x800;  // the last: a cord for each of the two places
constexpr std::uint32_t kSaid = kOurs + 0x10000, kSaidEach = 0x1100;  // the texts of their lines, and the names of their weapons behind them
static_assert(kAllRecords + kMostRecords * kRecordSize <= kAllThrown && kAllItems + (kGameItems + kMen * kLevels) * kItemSize <= kFilesAt && kGained + kMen * kGainedPlace <= kCostumes);
static_assert(kFirstThrown + kOfDw5 * kMostThrown == kPlayerThrown && kPlayerThrown + 2 * kPlayerThrows <= 0xFF && kAllThrown + 256 * kThrownSize <= kFlying && kFilesAt + kAllFiles * 8 <= kMore + 0x10000);
constexpr std::uint32_t kJointed = kMore + 0x10000, kJointedRoom = 0x3000, kMostJoints = 20, kBone = 0x90, kBefore = 0xF0;  // for each player: the joints of his weapon, their matrices, those of his body
static_assert(kJointed + 2 * kJointedRoom <= own::kGuests.end);
constexpr std::uint32_t kRowPicture = kMore + 0xB000, kRowPictureSize = 0x4840;
static_assert(kFilesAt + kAllFiles * 8 <= kRowPicture && kRowPicture + kRowPictureSize <= kMore + 0x10000);
static_assert(kSaid + kMen * kSaidEach <= kMore && kNames + kMen * kNameSize <= kGained && kTextRoom + kWeaponNames * kWeaponName <= kSaidEach);

// Empires (dw4ce_empires_samurai.cpp): there everybody of a battle may be one of them, not the players alone, so each who is in it has a place, the players the first ones. Who has which, and
// where the numbers of what he throws begin and how many he has, is noted here when a battle is set up; XL's two places go by the player. Behind that the game's tables of moves, bodies and
// swinging hair, copied with room for theirs, and their weapons with the pictures of them, which go to the card with the drawing
constexpr std::uint32_t kCast = kOfEmpires + 0x1800, kCastOf = kCast + 0x40, kCastCount = kCast + 0xC0, kMostPlaces = kOfSw1;  // for each place: who has it (+1); where his throws begin, how many
constexpr std::uint32_t kStylesHere = own::kStylesOfEmpires, kFirstStyle = 69, kGameStyles = 68, kBodiesHere = own::kBodiesOfEmpires, kGameBodies = 75, kSwingsHere = own::kSwingsOfEmpires, kGameSwings = 171;
constexpr std::uint32_t kWeaponsHere = kOfEmpires + 0xC000, kPicturesHere = kOfEmpires + 0x10000, kPictureEach = 0x280, kPicturePlace = 0x140, kCordsHere = kOfEmpires + 0x14000;
static_assert(kStylesHere + (kFirstStyle + kOfSw1) * kStyleSize <= kBodiesHere && kBodiesHere + (kBody + kMen) * kinds::kRowSize <= kSwingsHere && kSwingsHere + (96 + kBody + kMen + kOfSw1) * kinds::kSwingSize <= own::kSoldiersOfEmpires.end);
static_assert(kWeaponsHere + kMostPlaces * kWeaponPlace <= kPicturesHere && kPicturesHere + kMostPlaces * kPictureEach <= kCordsHere && kCordsHere + kMostPlaces * kCordRoom <= kOfEmpires + kOfEmpiresSize);
static_assert(kOfEmpires >= kJointed + 2 * kJointedRoom && kOfEmpires + kOfEmpiresSize <= own::kGuests.end);
constexpr std::uint32_t kSecondSwings = 160;  // behind the rows of every body there is, those of the soldiers of Samurai Warriors too (dw4ce_swguards.cpp)

// Xtreme Legends: whoever leads one of the players' squads with a weapon of Samurai Warriors has a place behind the two of the players. Each has his own, with his own models: what goes to the card
// with the drawing (joints, cords) is read there later, so two of them cannot share it. This memory is that of Empires' places; a saved state has it
constexpr std::uint32_t kMostLeads = 12, kLeadCount = kCast + 0xC1, kLeadRecord = kCast + 0xD0, kLeadWhich = kCast + 0xF0, kLeadSquad = kOfEmpires + 0x1E80;  // for each: his record, which of the eleven weapons, his squad
constexpr std::uint32_t kLeadWeapons = kOfEmpires + 0x2000, kLeadCords = kOfEmpires + 0x5000, kLeadJoints = kOfEmpires + 0xC000, kSentAt = kOfEmpires + 0x30000, kSentSize = 16;  // kSent: two for each place, a picture that goes to the card with the drawing: its packet, how long that is, what a model says to have it
static_assert(kLeadWeapons + kMostLeads * kWeaponPlace <= kLeadCords && kLeadCords + kMostLeads * kCordRoom <= kLeadJoints && kLeadJoints + kMostLeads * kJointedRoom <= kSentAt && kSentAt + (2 + kMostLeads) * 2 * kSentSize <= kLeadFiles);
static_assert(2 + kMostLeads <= kSlots && kLeadRecord + 2 * kMostLeads <= kLeadWhich && kLeadWhich + kMostLeads <= kCast + 0x100 && kLeadFiles + kLeadFilesSize <= kOfEmpires + kOfEmpiresSize);
std::uint32_t led() { return empires() ? 0 : std::min<std::uint32_t>(ld8(kLeadCount), kMostLeads); }

std::uint32_t places() { return empires() ? kMostPlaces : 2 + led(); }
std::uint32_t weapon_at(std::uint32_t place) { return empires() ? kWeaponsHere + place * kWeaponPlace : place < 2 ? kWeapons + place * kWeaponPlace : kLeadWeapons + (place - 2) * kWeaponPlace; }
std::uint32_t place_at(std::uint32_t at) { return empires() ? (at - kWeaponsHere) / kWeaponPlace : at >= kLeadWeapons && at < kLeadWeapons + kMostLeads * kWeaponPlace ? 2 + (at - kLeadWeapons) / kWeaponPlace : (at - kWeapons) / kWeaponPlace; }

struct Head {  // as build() of mods/build_dw5.py and build_sw1.py writes it
    std::uint32_t magic, version, first, files;
    char name[24];
    std::uint8_t number, cards, duel, eyes, woman, throws_, looks_, force;  // cards: how many more pieces his weapon has than one; duel: whose stance, by the kind of weapon
    std::uint8_t record[kRecordSize];
    std::uint16_t body[26];
    std::uint8_t swing[2][kinds::kSwingSize], style[kStyleSize], items[kLevels * kItemSize];
    std::uint16_t models[2][4], picture[4];  // of his four weapons, right and left, and the picture for both
    float boxes[2][4][6];
    std::uint8_t thrown[kPlayerThrows][kThrownSize], looks[kPlayerThrows], throws[106][8];
    std::uint16_t cries[2], counts[3], first_line;  // the two files of his cries; how many lines in each of the three lists; the number of the first
    std::uint16_t lines[kLines][2];                 // where the text is, which file is the recording
    char texts[kTextRoom], weapon_names[kWeaponNames][kWeaponName];
    std::uint16_t pictures[8];                      // his portrait, his painting, the pictures of his four weapons, the large ones of them in one
    std::uint8_t cord, common, nothing_[2];         // whether a cord hangs between the halves of his weapon (1 as DW5's, 2 and 3 as those of Samurai Warriors); which of them (1 the bone 32, 2 the bone 33) the motions everybody has put where
    float put[2][6];                                // turned, moved
    std::uint8_t cords[4][560];                     // the piece of the cord, with the picture of each of his weapons
    std::uint16_t third[4];                         // one more model for his hands, of each of his weapons (Samurai Warriors)
    std::uint8_t hold[3][2][2], hands[256][4];      // what is in the right, in the left hand (0 nothing, 1 the right model, 2 the left, 3 the third) and at which bone: usually, with
                                                    // hands[move][0], and between the pictures hands[move][1] and [2]; [3]: 1 nothing on the back, 2 and 4 the cord, 10 to 30 the ring round him
    float ends[4][5];                               // the cord of each weapon: how far from the bone 32, from the bone 33, how wide, where in the picture its colour is
    std::uint16_t back[2][4];                       // what is on his back, with each of his weapons: the model, its picture
    std::uint16_t joints[4];                        // the file with the joints of the weapon and their motions
    std::uint8_t joint[256];                        // which of the motions, for each move
    float fingers[20][3];                              // how the joints 20 to 31 and 35 to 42 hang where a motion says nothing about them
    std::uint8_t steps[256][8];                        // what Samurai Warriors knows of each move and XL has no place for (dw4ce_swmoves.cpp)
    float shots[12][8];                                // where the camera goes in the scene of his true Musou
};
static_assert(sizeof(Head) == 6892 + 4 + 48 + 4 * 560 + 16 * 49 + 8 + 12 + 256 * 4 + 80 + 16 + 8 + 256 + 20 * 12 + 256 * 8 + 12 * 32 && 0x90 + sizeof(Head::cords[0]) <= kCordRoom);

struct Man {
    Head head{};
    std::vector<std::uint8_t> portrait, painting;
    std::vector<std::uint32_t> files;  // sector and size
    const std::uint8_t *thrown_from(std::uint32_t move) const { return head.throws[move - 150]; }
};

const Man &man(std::uint32_t which) {
    static const std::array<Man, kMen> all = [] {
        std::array<Man, kMen> men;
        for (std::uint32_t k = 0; k < kMen; ++k) {
            Man &m = men[k];
            std::vector<std::uint8_t> file;
            const std::string number = std::to_string(k < kOfDw5 ? kFirstMan + k : k - kOfDw5), name = (k < kOfDw5 ? "/dw5_" : number.size() < 2 ? "/sw1_0" : "/sw1_") + number + ".bin";
            if (std::FILE *in = os::open(g_options.game_dir + name, "rb")) {
                std::fseek(in, 0, SEEK_END), file.resize(static_cast<std::size_t>(std::ftell(in))), std::fseek(in, 0, SEEK_SET);
                if (std::fread(file.data(), 1, file.size(), in) != file.size()) file.clear();
                std::fclose(in);
            }
            if (file.empty()) continue;
            if (file.size() > sizeof m.head) std::memcpy(&m.head, file.data(), sizeof m.head);
            const Head &h = m.head;
            if (h.magic != kMagic || h.version != kVersion || h.first != kFirstFile + files_from(k) || h.files > kMostFiles || file.size() < sizeof h + h.files * 8 || file.size() > kSectorsEach * disc::kSector) {
                std::fprintf(stderr, "[dw5] %s is not what this version needs\n", name.c_str() + 1);
                continue;
            }
            m.files.resize(h.files * 2), std::memcpy(m.files.data(), file.data() + sizeof h, m.files.size() * 4);
            const auto piece = [&](std::uint32_t number) {
                const std::uint32_t i = (number - h.first) * 2;
                const auto from = file.begin() + static_cast<std::ptrdiff_t>(m.files.at(i)) * disc::kSector;
                return std::vector<std::uint8_t>(from, from + static_cast<std::ptrdiff_t>(m.files.at(i + 1)));
            };
            m.portrait = piece(h.pictures[0]), m.painting = piece(h.pictures[1]);
            disc::add_extra(kSectors + k * kSectorsEach, std::move(file));
            std::fprintf(stderr, "[dw5] %s is here, officer %u\n", h.name, kRecord + k);
        }
        return men;
    }();
    return all[which];
}
std::uint32_t sectors(std::uint32_t k, std::uint32_t number) { return kSectors + k * kSectorsEach + man(k).files[(number - man(k).head.first) * 2]; }

void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
void put(std::uint32_t at, const void *from, std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; ++i) st8(at + i, static_cast<const std::uint8_t *>(from)[i]);
}
void copy(std::uint32_t to, std::uint32_t from, std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; i += 4) st32(to + i, ld32(from + i));
}
float f32(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void put_f(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }

// Which of them a number stands for, counted from `first` on, `each` for every one; kNobody: none
std::uint32_t which(std::uint32_t number, std::uint32_t first, std::uint32_t each = 1) {
    const std::uint32_t k = (number - first) / each;
    return number >= first && k < kMen && on() && present(k) ? k : kNobody;
}
std::uint32_t name_number(std::uint32_t k) { return k < kOfDw5 ? kName + k : kSamuraiName + k - kOfDw5; }
std::uint32_t of_name(std::uint32_t name) {
    const std::uint32_t k = name >= kSamuraiName ? which(name, kSamuraiName - kOfDw5) : which(name, kName);
    return k != kNobody && name_number(k) == name ? k : kNobody;
}
std::uint32_t record_at(std::uint32_t record) { return ld32(game().records) + record * game().record_size; }
bool of_empires(std::uint32_t record) { return record - kEmpiresRecord < kOfSw1 || record - game().first_player < 2; }
std::uint32_t of_record(std::uint32_t record) {
    if (!on() || (empires() ? !ld32(game().records) || !of_empires(record) : ld32(game().records) != kAllRecords || record >= kMostRecords)) return kNobody;
    return which(ld8(record_at(record) + kRecordBody), kBody);
}
std::uint32_t own(std::uint32_t k) { return record_at(empires() ? kEmpiresRecord + k - kOfDw5 : kRecord + k); }
std::uint32_t of_player(std::uint32_t player) { return empires() ? game().first_player + player : ld16(kPlayers + player * kPlayerSize + kPlayerInBattle); }

struct Swing {
    std::uint32_t at = 0, sort = 1;  // the points of his weapon (two of 1C30 bytes), what kind of blow it was last
} g_swings[std::max(kMostPlaces, 2 + kMostLeads)];
// Whom of them a player plays in this battle
std::uint32_t plays(std::uint32_t player) { return player < 2 && ld32(empires() ? 0x3C8118 : kPlayersHere) >> player & 1 ? of_record(of_player(player)) : kNobody; }
// Whose weapon a player fights with, and so whose moves, effects and rules those are. In Xtreme Legends that need not be who he is: with WEAPON LOOT anybody can carry a weapon of theirs, and they
// somebody else's (dw4ce_loot.cpp puts the kind into the record he has in the battle). His body, his voice and his name stay with him: plays()
std::uint32_t armed(std::uint32_t record) {  // Empires: everybody who is in a battle has the kind of his weapon in his record
    constexpr std::uint32_t kFirstMade = 42, kMade = 4;
    return on() && ld32(game().records) && (of_empires(record) || record - kFirstMade < kMade) ? which(ld8(record_at(record) + game().record_weapon), kKind) : kNobody;
}
std::uint32_t fights(std::uint32_t player) {
    if (empires()) return player < 2 && ld32(0x3C8118) >> player & 1 ? armed(of_player(player)) : kNobody;
    if (player > 1 || !on() || !(ld32(kPlayersHere) >> player & 1) || ld32(game().records) != kAllRecords) return kNobody;
    const std::uint32_t record = of_player(player);
    return record < kMostRecords ? which(ld8(record_at(record) + game().record_weapon), kKind) : kNobody;
}
// A figure in a menu: whose weapon does he hold?
std::uint32_t in_hands(std::uint32_t person) {
    const std::uint32_t drawn = ld8(person + 0x196), body = drawn == 0xFF || !drawing_records() ? 0 : ld32(drawing_records() + drawn * kDrawnSize + 0x34);
    for (std::uint32_t place = 0; body && place < 2; ++place)
        for (const std::uint32_t side : {8u, 12u})
            if (const std::uint32_t held = ld32(body + game().held + side), at = weapon_at(place); held >= at && held < at + kWeaponPlace && ld32(at + kWhose)) return ld32(at + kWhose) - 1;
    return kNobody;
}
// Who leads a squad with a weapon of theirs (Xtreme Legends): which of the leaders somebody on the field is. Two may have one record, as each player has squads
std::uint32_t lead_of(std::uint32_t person) {
    const std::uint32_t record = ld32(person + 0x19C);
    std::uint32_t is = kNobody, more = 0;
    for (std::uint32_t i = 0, n = led(); i < n; ++i)
        if (ld16(kLeadRecord + i * 2) == record && !more++) is = i;
    if (more < 2) return is;
    const std::uint32_t squad = ld32(member_record((person - character(0)) / here().character_size));
    for (std::uint32_t i = 0, n = led(); i < n; ++i)
        if (ld16(kLeadRecord + i * 2) == record && ld32(kLeadSquad + i * 4) == squad) return i;
    return is;
}
// The same of somebody on the field. In Xtreme Legends the computer plays none of them but the leaders of the players' squads
std::uint32_t armed_as(std::uint32_t person) {
    if (empires()) {
        const std::uint32_t k = armed(ld32(person + 0x19C));
        if (k != kNobody || ld32(0x3C8130) & 0x9000) return k != kNobody ? k : which(ld8(person + 0x192), kBody);
        return in_hands(person) != kNobody ? in_hands(person) : which(ld8(person + 0x192), kBody);
    }
    const std::uint32_t player = ld32(person + 0x19C) - first_player();
    if (ld32(0x3626F0) & 0x9000) {
        if (player < 2) return fights(player);
        const std::uint32_t i = led() && on() ? lead_of(person) : kNobody;
        return i == kNobody ? kNobody : ld8(kCast + 2 + i) - 1u;
    }
    if (const std::uint32_t k = in_hands(person); k != kNobody) return k;
    return player < 2 ? fights(player) : kNobody;
}
// Who has this place, and which place somebody has
std::uint32_t in_place(std::uint32_t place) {
    if (!empires() && place < 2) return fights(place);
    if (!empires()) {
        const std::uint32_t k = place < places() && on() ? ld8(kCast + place) - 1u : kNobody;
        return present(k) ? k : kNobody;
    }
    const std::uint32_t k = place < kMostPlaces && place < ld8(kCastCount) && on() ? ld8(kCast + place) - 1u : kNobody;
    return present(k) ? k : kNobody;
}
std::uint32_t place_of(std::uint32_t k) {
    for (std::uint32_t place = 0; place < places(); ++place)
        if (k != kNobody && in_place(place) == k) return place;
    return kNobody;
}
// The numbers of what he throws
std::uint32_t throws_from(std::uint32_t place) { return empires() || place > 1 ? ld16(kCastOf + place * 4) : kPlayerThrown + place * kPlayerThrows; }
std::uint32_t throws_many(std::uint32_t place) { return empires() || place > 1 ? ld16(kCastOf + place * 4 + 2) : kPlayerThrows; }
// The same as far as it is the first who has him
std::uint32_t plays_first(std::uint32_t player) { return player && plays(1) == plays(0) ? kNobody : plays(player); }
void in_record(std::uint32_t player, std::uint32_t place, std::uint32_t v) {  // in his own and in the one the battle has
    st8(own(plays(player)) + place, static_cast<std::uint8_t>(v)), st8(record_at(of_player(player)) + place, static_cast<std::uint8_t>(v));
}

void files() {
    for (std::uint32_t k = 0; k < kMen; ++k)
        for (std::uint32_t i = 0; i < std::min<std::size_t>(man(k).files.size(), numbered(k) * 2); i += 2)
            st32(kFilesAt + (files_from(k) * 2 + i) * 4, kSectors + k * kSectorsEach + man(k).files[i]), st32(kFilesAt + (files_from(k) * 2 + i + 1) * 4, man(k).files[i + 1]);
}

}  // namespace
std::uint32_t samurai_of(std::uint32_t slot) {
    if (slot >= 2 && !empires()) return samurai_in(slot);
    if (slot >= 2) return slot < kSlots && place_of(slot - 2 + kOfDw5) != kNobody ? slot - 2 : kNobody;
    const std::uint32_t k = on() ? fights(slot) : kNobody;
    return k == kNobody || k < kOfDw5 ? kNobody : k - kOfDw5;
}
std::uint32_t carried_by(std::uint32_t record) {
    const std::uint32_t k = empires() ? armed(record) : kNobody;
    return k == kNobody || k < kOfDw5 ? kOfSw1 : k - kOfDw5;
}
void arm(std::uint32_t record, std::uint32_t k) {
    st8(record_at(record) + kRecordStyle, static_cast<std::uint8_t>(kFirstStyle + k)), st8(record_at(record) + game().record_weapon, static_cast<std::uint8_t>(kFirstKind + k));
}
std::uint32_t record_in_slot(std::uint32_t slot) {
    for (std::uint32_t record = 42; record < 46; ++record)
        if (carried_by(record) == slot - 2) return record;
    return kEmpiresRecord + slot - 2;
}
std::uint32_t samurai_in(std::uint32_t place) {
    const std::uint32_t k = on() ? in_place(place) : kNobody;
    return k == kNobody || k < kOfDw5 ? kNobody : k - kOfDw5;
}
std::uint32_t place_of_body(std::uint32_t body) { return on() ? place_of(::dw4ce::dw5::which(body, kBody)) : kNobody; }
std::uint32_t first_player() { return game().first_player ? game().first_player : ld32(kRecordCount) - 4u; }
std::uint32_t slot_of(std::uint32_t man_) {
    if (!on()) return kNobody;
    const std::uint32_t player = ld32(man_ + 0x19C) - first_player();
    if (player < 2) return fights(player) != kNobody ? player : kNobody;
    if (!empires()) {
        const std::uint32_t i = led() ? lead_of(man_) : kNobody;
        return i == kNobody || samurai_in(2 + i) == kNobody ? kNobody : 2 + i;
    }
    const std::uint32_t k = armed(ld32(man_ + 0x19C));
    return place_of(k) == kNobody ? kNobody : 2 + k - kOfDw5;
}
const std::uint8_t *steps_of(std::uint32_t slot) {
    const std::uint32_t k = !on() ? kNobody : slot < 2 ? fights(slot) : !empires() ? in_place(slot) : slot < kSlots ? slot - 2 + kOfDw5 : kNobody;
    return k == kNobody || k < kOfDw5 || !present(k) ? nullptr : man(k).head.steps[0];
}
bool thrown_of(std::uint32_t what, std::uint32_t &place, std::uint32_t &which) {
    for (place = 0; on() && place < places(); ++place)
        if (which = what - throws_from(place); which < throws_many(place) && (empires() || place > 1 || !led() || fights(place) != kNobody)) return true;  // (leaders may have the numbers of a player who has nothing of theirs)
    return false;
}
const float *shots_of(std::uint32_t player) {
    const std::uint32_t k = on() ? fights(player) : kNobody;
    return k == kNobody || k < kOfDw5 ? nullptr : man(k).head.shots[0];
}
namespace {
// Whose this is, by its number in the table of what attacks throw
std::uint32_t thrower(std::uint32_t what) {
    std::uint32_t place = 0, n = 0;
    const std::uint32_t k = !empires() && what < kPlayerThrown ? which(what, kFirstThrown, kMostThrown) : kNobody;
    return k != kNobody ? k : thrown_of(what, place, n) ? in_place(place) : kNobody;
}
std::uint32_t throws_used(std::uint32_t k) {  // how many of the 32 places in his file have something
    std::uint32_t n = kPlayerThrows;
    while (n && std::all_of(man(k).head.thrown[n - 1], man(k).head.thrown[n - 1] + kThrownSize, [](std::uint8_t v) { return v == 0; })) --n;
    return n;
}
// What a man of Samurai Warriors throws; what follows from something stands in his file with the number the first player's have in XL
void player_throws(std::uint32_t place) {
    const std::uint32_t k = on() ? in_place(place) : kNobody;
    if (k == kNobody || k < kOfDw5 || ld32(game().thrown) != kAllThrown) return;
    const std::uint32_t from = throws_from(place), at = kAllThrown + from * kThrownSize, n = throws_many(place);
    put(at, man(k).head.thrown, n * kThrownSize);
    for (std::uint32_t i = 0; from != kPlayerThrown && i < n; ++i)
        if (const std::uint32_t next = at + i * kThrownSize + 0x2B; ld8(next) >= kPlayerThrown) st8(next, static_cast<std::uint8_t>(ld8(next) - kPlayerThrown + from));
}

// How hair and clothes swing: a row behind the last of the copy of the table that dw4ce_figures.cpp has for its own figures too. The two costumes differ in it
void swing(std::uint32_t k, std::uint32_t look) {
    const std::uint32_t was = ld32(game().swing), is = empires() ? kSwingsHere : kinds::kSwing, before = empires() ? 96 : 88;  // (what stands before a body's row: those of Empires have four more bodies with three rows)
    if (!was) return;
    if (was != is) copy(is, was, (empires() ? kGameSwings : kinds::kGameSwings) * kinds::kSwingSize), st32(game().swing, is);
    put(is + (before + kBody + k) * kinds::kSwingSize, man(k).head.swing[empires() ? 0 : look >> 1 & 1], kinds::kSwingSize);
    if (empires() && k >= kOfDw5) put(is + (before + kSecondSwings + k - kOfDw5) * kinds::kSwingSize, man(k).head.swing[1], kinds::kSwingSize);  // (two of them may stand there in different ones)
}

void style(std::uint32_t k, std::uint32_t row) {
    const std::uint32_t at = (empires() ? kStylesHere : game().styles) + row * kStyleSize;
    put(at, man(k).head.style, kStyleSize);
    st8(at + 4, static_cast<std::uint8_t>(row)), st8(at + 5, static_cast<std::uint8_t>(row));
    for (std::uint32_t i = 8; empires() && i < kStyleSize; i += 2)
        if (ld16(at + i) == guests::kXl.nothing) st16(at + i, static_cast<std::uint16_t>(game().nothing));
}

// Xtreme Legends: the two rows are the game's own (66 and 67, the last of its table, without a move of their own). Up to 1.30 one of them was written over at every start, and with the disc of Samurai Warriors the two
// people of a duel's scene fell, ran away or were not there, whoever they were. So ours stand in them only while one of the 19 plays, and never while a scene runs
std::uint32_t g_row_of[2] = {kNobody, kNobody};  // whose is to stand in each of them
bool g_scene_rows = false;                       // a scene runs: they are the game's own now
void rows_as_the_game() {
    for (const std::uint32_t row : kStyle) {
        const std::uint32_t at = game().styles + row * kStyleSize;
        st8(at, 0), st8(at + 1, 5), st16(at + 2, 0), st8(at + 4, static_cast<std::uint8_t>(row)), st8(at + 5, static_cast<std::uint8_t>(row)), st16(at + 6, 0);
        for (std::uint32_t i = 8; i < kStyleSize; i += 2) st16(at + i, static_cast<std::uint16_t>(guests::kXl.nothing));
    }
}

// The joints of a weapon that has some (Okuni's umbrella, Hideyoshi's staff): two rooms, in XL one for each player, in Empires one for each of these two
std::uint32_t joint_room(std::uint32_t at) { return empires() ? ld32(at + kWhose) - 1 == kOfDw5 + 7 ? 0 : 1 : place_at(at); }
std::uint32_t joints_of(std::uint32_t at) { return (joint_room(at) < 2 ? kJointed + joint_room(at) * kJointedRoom : kLeadJoints + (joint_room(at) - 2) * kJointedRoom) + 0x10; }
// Which of his four weapons somebody has: the game counts eleven, by how much he has fought with it (0x13D5B0), or the seventh in one of its modes
std::uint32_t weapon_of(std::uint32_t level) { return std::min(level / 3, 3u); }
std::uint32_t level_of(Cpu &c, std::uint32_t k) {
    if (ld8(0x46ECFA) == 6) return 6;
    Guest g(c);
    g.arg(0, kKind + k);
    return g.call(0x13D5B0);
}

void no_weapons() {
    for (std::uint32_t place = 0; place < places(); ++place)
        for (std::uint32_t i = 0; i < kWeaponPlace; i += 4) st32(weapon_at(place) + i, 0);  // as the game does with its own
}
void load_weapon(Cpu &c, std::uint32_t place, std::uint32_t k, std::uint32_t weapon) {
    const std::uint32_t at = weapon_at(place);
    const Head &h = man(k).head;
    st32(at + kWhose, k + 1), st32(at + kWhich, weapon);
    Guest g(c);
    const bool scene = empires() && ld32(here().flags) & 0x2000000;  // it asks the disc for nothing, all it needs comes in packs
    const auto fetch = [&](std::uint32_t number) { return scene ? file_now(number) : (g.arg(0, number), g.call(game().file_queued)); };
    for (std::uint32_t side = 0; side < 2; ++side) {
        put(at + kBoxes + side * 24, h.boxes[side][weapon], 24);
        if (h.models[side][weapon]) st32(at + side * kBlock + kPointer, fetch(h.models[side][weapon]));
    }
    if (h.third[weapon]) st32(at + kThird + kPointer, fetch(h.third[weapon]));
    if (h.back[0][weapon]) st32(at + kBack + kPointer, fetch(h.back[0][weapon]));
    if (h.back[1][weapon]) st32(at + kBackPicture, fetch(h.back[1][weapon]));
    if (h.joints[weapon]) st32(at + kJoints, fetch(h.joints[weapon]));
    st32(joints_of(at) - 0x10, 0);
    st32(at + kPicture, fetch(h.picture[weapon]));
}

bool wanted(std::uint32_t k) {
    static const bool dw5 = std::getenv("DW4_DW5") != nullptr || std::getenv("DW4_ZUOCI") != nullptr, sw1 = std::getenv("DW4_SW1") != nullptr;  // DW4_DW5=1, DW4_SW1=1: whatever the settings say
    return k < kOfDw5 ? dw5 : sw1 || settings().samurai;
}

}  // namespace

bool on() {
    if (running() == Game::Other || settings().original || (!wanted(0) && !wanted(kOfDw5))) return false;
    static const bool any = [] {
        for (std::uint32_t k = 0; k < kMen; ++k)
            if (!man(k).files.empty()) return true;
        return std::fprintf(stderr, "[dw5] no dw5_42.bin to dw5_47.bin and no sw1_00.bin to sw1_18.bin\n"), false;
    }();
    return any;
}
bool present(std::uint32_t k) { return k < kMen && (k >= kOfDw5 || !empires()) && wanted(k) && !man(k).files.empty(); }  // (those of DW5 are for XL only)
bool is(std::uint32_t record) { return of_record(record) != kNobody; }
static_assert(kFirstBody == kBody + kOfDw5 && kFirstKind == kKind + kOfDw5 && kFirstStyle == kFirstMovesInEmpires);
bool samurai_kind(std::uint32_t kind) { return kind >= kFirstKind && which(kind, kKind) != kNobody; }
bool samurai(std::uint32_t record) { return is(record) && of_record(record) >= kOfDw5; }
bool ours(std::uint32_t block) { return on() && !empires() && ((block >= kWeapons && block < kWeapons + 2 * kWeaponPlace) || (block >= kLeadWeapons && block < kLeadWeapons + led() * kWeaponPlace)); }
std::uint32_t made_after(std::uint32_t which) { return which < kOfSw1 ? man(kOfDw5 + which).head.duel : 0; }
std::uint32_t force(std::uint32_t record) {
    const std::uint32_t k = of_record(record);
    return k == kNobody ? 8u : man(k).head.force;
}
std::uint32_t gained(std::uint32_t record, bool xtreme) { return kGained + std::min(of_record(record), kMen - 1) * kGainedPlace + (xtreme ? kGainedSize : 0); }
std::uint32_t name_text(std::uint32_t name) {
    const std::uint32_t k = of_name(name);
    return k == kNobody ? 0 : kNames + k * kNameSize;
}

// 0x13D950: the records of all officers have been read; the address of the first is in its place
std::uint32_t records_read(Cpu &) {
    if (!on() || ld32(kRecordCount) != kGameRecords) return 0;
    std::uint32_t used = 0;
    for (std::uint32_t i = 0x1800; i < kOfEmpiresSize; i += 4) used += ld32(kOfEmpires + i) != 0, st32(kOfEmpires + i, 0);
    static bool first = true;
    if (std::exchange(first, false) && used) std::fprintf(stderr, "[memory] the place of the leaders with weapons of Samurai Warriors was NOT empty: %u words\n", used);
    copy(kAllRecords, ld32(game().records), kGameRecords * kRecordSize);
    st32(game().records, kAllRecords);  // before own() is asked, which goes by it: in 1.30 the 19 were written behind the game's own table, and nobody had them on the select screen
    for (std::uint32_t k = kMen; k-- > 0;) {
        for (std::uint32_t i = 0; i < kRecordSize; i += 4) st32(own(k) + i, 0);
        if (!present(k)) continue;
        const Head &h = man(k).head;
        put(own(k), h.record, kRecordSize);
        st16(own(k), static_cast<std::uint16_t>(name_number(k))), st8(own(k) + kRecordVoice, static_cast<std::uint8_t>(kVoice + h.woman));
        put(kNames + k * kNameSize, h.name, kNameSize - 1);
        put(kinds::kRows + (kBody + k) * kinds::kRowSize, h.body, kinds::kRowSize);
    }
    files();
    return 0;
}

// Empires 0x13D060: the same there. Behind its 280 officers of a campaign (0x118 stands for nobody) 23 rows are empty and alike, so theirs go into those: the number of an officer stays that of his
// record. A record is two bytes longer: life and Musou before the attack; what else XL's does not know is taken from the character each of them is made after. And the tables of moves and bodies
// go to our memory, where there is room behind them
std::uint32_t records_in_empires(Cpu &) {
    const std::uint32_t all = ld32(game().records);
    if (!on() || !all) return samurai::tables(0, 0), 0;
    static_assert(kEmpiresRecord + kOfSw1 <= 303);
    std::uint32_t used = 0;
    for (std::uint32_t i = 0; i < kOfEmpiresSize; i += 4) used += ld32(kOfEmpires + i) != 0, st32(kOfEmpires + i, 0);  // (and nothing is left of the last time the game was here)
    static bool first = true;
    if (std::exchange(first, false)) std::fprintf(stderr, used ? "[memory] the place of the 19 in Empires was NOT empty: %u words\n" : "[samurai] their place in memory was empty\n", used);
    copy(kStylesHere, game().styles, kGameStyles * kStyleSize), copy(kBodiesHere, game().bodies, (kGameBodies * kinds::kRowSize + 3) & ~3u);
    for (std::uint32_t k = kOfDw5; k < kMen; ++k) {
        if (!present(k)) continue;
        const Head &h = man(k).head;
        const std::uint32_t at = own(k), like = record_at(h.duel);
        for (std::uint32_t i = 0; i < game().record_size; ++i) st8(at + i, i < 8 ? h.record[i] : i >= 12 && i < 21 ? h.record[i - 2] : ld8(like + i));
        st16(at, static_cast<std::uint16_t>(name_number(k))), st8(at + kRecordVoice, static_cast<std::uint8_t>(kVoice + h.woman));
        st8(at + game().record_weapon, static_cast<std::uint8_t>(kKind + k)), st8(at + 24, h.record[23]);
        put(kNames + k * kNameSize, h.name, kNameSize - 1);
        style(k, kFirstStyle + k - kOfDw5), st8(at + kRecordStyle, static_cast<std::uint8_t>(kFirstStyle + k - kOfDw5));
        for (std::uint32_t i = 0; i < kinds::kRowSize / 2; ++i) st16(kBodiesHere + (kBody + k) * kinds::kRowSize + i * 2, static_cast<std::uint16_t>(h.body[i] == guests::kXl.nothing ? game().nothing : h.body[i]));
    }
    files();
    samurai::tables(kStylesHere - game().styles, kBodiesHere - game().bodies);
    std::fprintf(stderr, "[samurai] they are officers %u to %u of Empires\n", kEmpiresRecord, kEmpiresRecord + kOfSw1 - 1);
    return 0;
}

// Empires: who of them fights in this battle, by the numbers 0 to 18 (the players' are known already)
void cast(Cpu &c, const std::vector<std::uint32_t> &others) {
    swfx::clear();
    for (Swing &s : g_swings) s = {};
    for (std::uint32_t i = 0; i < 0x100; i += 4) st32(kCast + i, 0);
    if (!on()) return;
    files();
    std::uint32_t n = 0, from = kFirstThrown;
    const auto add = [&](std::uint32_t k, std::uint32_t look) {
        if (k == kNobody || k < kOfDw5 || !present(k) || n >= kMostPlaces) return;
        for (std::uint32_t i = 0; i < n; ++i)
            if (ld8(kCast + i) == k + 1) return;
        std::uint32_t many = throws_used(k);
        if (from + many > 0xFF) many = 0, std::fprintf(stderr, "[samurai] no numbers left for what %s throws\n", man(k).head.name);
        st8(kCast + n, static_cast<std::uint8_t>(k + 1)), st16(kCastOf + n * 4, static_cast<std::uint16_t>(from)), st16(kCastOf + n * 4 + 2, static_cast<std::uint16_t>(many));
        st8(kCastCount, static_cast<std::uint8_t>(++n));
        from += many;
        swing(k, look), player_throws(n - 1);
        std::fprintf(stderr, "[samurai] %s is in this battle, place %u, throws %u from %u\n", man(k).head.name, n - 1, many, from - many);
    };
    for (std::uint32_t player = 0; player < 2; ++player) add(fights(player), plays(player) == fights(player) ? samurai::look_of(c, player) : 0);
    for (const std::uint32_t m : others) add(m + kOfDw5, 0);
}

// 0x1C8D14: the values of all weapons have been read
std::uint32_t items_read(Cpu &) {
    if (!on() || !ld32(game().items)) return 0;
    copy(kAllItems, ld32(game().items), kGameItems * kItemSize);
    for (std::uint32_t k = 0; k < kMen; ++k) put(kAllItems + (kGameItems + k * kLevels) * kItemSize, man(k).head.items, kLevels * kItemSize);
    st32(game().items, kAllItems);
    return 0;
}

// 0x145D80: a0 the number of a name
std::uint32_t name_asked(Cpu &c) {
    const std::uint32_t text = name_text(c.r[4].w[0]);
    if (!text) return 0;
    set(c.r[2], text);
    return c.r[31].w[0] | kReturn;
}

// Which of his looks the select screen shows: DW5 has two costumes, each in two colours, and they stand in his row as those of the game's own characters do. Of two costumes in
// one colour the second is the game's number 2: it takes half of the number for the body
constexpr std::uint32_t kGameLooks = 4;
std::uint32_t costume(std::uint32_t record) {
    const std::uint32_t k = of_record(record);
    return k == kNobody ? 0 : ld8(kCostumes + k) % kGameLooks;
}
bool second_look(std::uint32_t look) { return (look >> 1 & 3) == 1; }
std::uint32_t swing_of(std::uint32_t body, std::uint32_t look) {
    const std::uint32_t k = body - kBody;
    return body < kBody + kOfDw5 || k >= kMen ? 0 : kSwingsHere + (96 + (second_look(look) ? kSecondSwings + k - kOfDw5 : kBody + k)) * kinds::kSwingSize;
}
std::uint32_t looks(std::uint32_t record) {
    const std::uint32_t k = of_record(record);
    return k == kNobody ? 1 : man(k).head.looks_;
}
std::uint32_t look_value(std::uint32_t record, std::uint32_t which) { return which % looks(record) * (kGameLooks / looks(record)); }
std::uint32_t look_place(std::uint32_t record, std::uint32_t look) { return look / (kGameLooks / looks(record)); }
void wear(std::uint32_t record, std::uint32_t look) {
    if (const std::uint32_t k = of_record(record); k != kNobody) st8(kCostumes + k, static_cast<std::uint8_t>(look % kGameLooks));
}

// What they have gained is in a file beside the memory card: for each 24 bytes for everything but the Xtreme mode, 24 for that, and how much he has fought with his weapon
std::string gained_path(bool samurai) { return g_options.memcard_path.empty() ? std::string{} : g_options.memcard_path + (samurai ? ".sw1" : ".dw5"); }
constexpr std::uint32_t kGainedAll = kGainedSize * 2 + 2, kWeaponValue = kGainedSize * 2;
template <std::uint32_t kFrom, std::uint32_t kCount> struct Gained {  // a file for each of the two games, so that the first one stayed what it was
    char mark[4] = {'D', '4', kFrom ? 'S' : 'D', kFrom ? '1' : '5'};
    std::uint32_t version = 1;
    std::uint8_t men[kCount][kGainedAll]{};
    void read() {
        std::FILE *f = os::open(gained_path(kFrom), "rb");
        if (!f) return;
        Gained all;
        if (std::fread(&all, sizeof all, 1, f) == 1 && !std::memcmp(&all, this, 8))
            for (std::uint32_t k = 0; k < kCount; ++k)
                if (all.men[k][0] && all.men[k][kGainedSize]) put(kGained + (kFrom + k) * kGainedPlace, all.men[k], kGainedAll);
        std::fclose(f);
    }
    void write() {
        for (std::uint32_t k = 0; k < kCount; ++k)
            for (std::uint32_t i = 0; i < kGainedAll; ++i) men[k][i] = static_cast<std::uint8_t>(ld8(kGained + (kFrom + k) * kGainedPlace + i));
        std::string why;
        if (!os::replace_file(gained_path(kFrom), this, sizeof *this, &why)) std::fprintf(stderr, "[dw5] %s\n", why.c_str());
    }
};
void load() {
    for (std::uint32_t k = 0; k < kMen && on(); ++k) st16(kGained + k * kGainedPlace + kWeaponValue, 0);
    if (!on() || g_options.memcard_path.empty()) return;
    if (wanted(0)) Gained<0, kOfDw5>().read();
    if (wanted(kOfDw5)) Gained<kOfDw5, kOfSw1>().read();
}
void save() {
    if (!on() || empires() || ld32(game().records) != kAllRecords || g_options.memcard_path.empty()) return;
    if (wanted(0)) Gained<0, kOfDw5>().write();
    if (wanted(kOfDw5)) Gained<kOfDw5, kOfSw1>().write();
}

// 0x13B740: where the experience with a kind of weapon stands (a0 the kind); the game has a place for each of its 47
std::uint32_t weapon_value(Cpu &c) {
    const std::uint32_t k = which(c.r[4].w[0], kKind);
    if (k == kNobody) return 0;
    officers::gained_ready();  // (with one of the 19 somebody has asked before; a created officer with their weapon may be the first)
    static const char *level = std::getenv("DW4_DW5_LEVEL");  // for tests: he has this one of the eleven, 0 to 10; how much each needs is in the game's table
    if (level) st16(kGained + k * kGainedPlace + kWeaponValue, ld16(0x333124 - (10 - std::clamp(std::atoi(level), 0, 10)) * 2));
    set(c.r[2], kGained + k * kGainedPlace + kWeaponValue);
    return c.r[31].w[0] | kReturn;
}

// A battle is being put together
bool taken() { return on() && (led() || in_place(0) != kNobody || in_place(1) != kNobody); }
namespace {
}
void battle() {
    swfx::clear();
    for (Swing &s : g_swings) s = {};
    g_row_of[0] = g_row_of[1] = kNobody, g_scene_rows = false;
    if (!empires() && on()) rows_as_the_game();
    for (std::uint32_t player = 0; player < 2; ++player) {
        const std::uint32_t is = plays(player), k = fights(player), row = kStyle[player && fights(0) != kNobody && fights(0) != k], look = ld8(kLookOf + player * 8);
        if (is == kNobody && k == kNobody) continue;
        files();
        if (is != kNobody) swing(is, look);
        if (k != kNobody && k != is) swing(k, 0);  // (how tall he is for whom these moves were made stands there: the game goes by it, 0x1CE860, and with none nobody was to be seen)
        if (is == k) in_record(player, kRecordStyle, row);
        if (k != kNobody) style(k, row), st8(record_at(of_player(player)) + kRecordStyle, static_cast<std::uint8_t>(row)), player_throws(player), g_row_of[row == kStyle[1]] = k;
        static constexpr const char *kGames = "one of the game's own";
        std::fprintf(stderr, "[dw5] player %u is %s, look %u, style %u, with the weapon of %s\n", player + 1, is != kNobody ? man(is).head.name : kGames, look, ld8(record_at(of_player(player)) + kRecordStyle), k != kNobody ? man(k).head.name : kGames);
    }
}

// Who leads a squad with a weapon of theirs. Behind battle(); his record has been given the kind of weapon already (loot::lend), here it gets the moves, and he a place of his own
void lead(std::uint32_t record, std::uint32_t squad, std::uint32_t kind, std::uint32_t level) {
    const std::uint32_t k = which(kind, kKind), i = led(), place = 2 + i;
    if (empires() || k == kNobody || k < kOfDw5 || ld32(game().records) != kAllRecords) return;
    if (i == kMostLeads) return void(std::fprintf(stderr, "[dw5] too many leaders with weapons of Samurai Warriors\n"));
    // What he throws: the numbers of DW5's six are free as long as none of them is there, and those of a player who has no weapon of theirs. Two with the same weapon share them
    std::uint32_t from = 0, many = throws_used(k);
    bool dw5_here = false;
    for (std::uint32_t n = 0; n < kOfDw5; ++n) dw5_here |= present(n);
    for (std::uint32_t n = 2; n < place && !from; ++n)
        if (ld8(kCast + n) == k + 1) from = throws_from(n), many = throws_many(n);
    for (std::uint32_t room = 0; room < 3 && !from; ++room) {
        if (room ? fights(room - 1) != kNobody : dw5_here) continue;
        const std::uint32_t first = room ? kPlayerThrown + (room - 1) * kPlayerThrows : kFirstThrown, end = room ? first + kPlayerThrows : kPlayerThrown;
        std::uint32_t next = first;
        for (std::uint32_t n = 2; n < place; ++n)
            if (throws_from(n) >= first && throws_from(n) < end) next = std::max(next, throws_from(n) + throws_many(n));
        if (next + many <= end) from = next;
    }
    if (!from) from = kFirstThrown, many = 0, std::fprintf(stderr, "[dw5] no numbers left for what a leader with the weapon of %s throws\n", man(k).head.name);
    st8(kCast + place, static_cast<std::uint8_t>(k + 1)), st16(kCastOf + place * 4, static_cast<std::uint16_t>(from)), st16(kCastOf + place * 4 + 2, static_cast<std::uint16_t>(many));
    st16(kLeadRecord + i * 2, static_cast<std::uint16_t>(record)), st8(kLeadWhich + i, static_cast<std::uint8_t>(level)), st32(kLeadSquad + i * 4, squad);
    st8(kLeadCount, static_cast<std::uint8_t>(i + 1));
    files(), swing(k, 0), style(k, swlead::kFirstStyle + k - kOfDw5), player_throws(place);
    st8(record_at(record) + kRecordStyle, static_cast<std::uint8_t>(swlead::kFirstStyle + k - kOfDw5));
    if (const std::uint32_t his = which(ld8(record_at(record) + kRecordBody), kBody); his != kNobody && his != k) swing(his, 0);
    std::fprintf(stderr, "[dw5] record %u leads a squad with weapon %u of %s, place %u, style %u, throws %u from %u\n", record, weapon_of(level), man(k).head.name, place, swlead::kFirstStyle + k - kOfDw5, many, from);
}
std::uint32_t leads() { return led(); }
void no_leads() { if (!empires()) st8(kLeadCount, 0); }
std::uint32_t slots() { return empires() ? kSlots : 2 + led(); }
std::uint32_t body_of_moves(std::uint32_t person) {
    const std::uint32_t k = on() ? armed_as(person) : kNobody;
    return k == kNobody ? 0 : kBody + k;
}
std::uint32_t person_in(std::uint32_t slot) {
    const std::uint32_t is = slot < 2 ? first_player() + slot : empires() ? record_in_slot(slot) : slot < 2 + led() ? ld16(kLeadRecord + (slot - 2) * 2) : kNobody;
    for (std::uint32_t who = 0; is != kNobody && who < (slot < 2 ? 64u : people()); ++who)
        if (ld32(character(who) + 0x19C) == is && (slot < 2 || empires() || (ld8(character(who) + 0x1AE) != 0xFF && lead_of(character(who)) == slot - 2))) return who;
    return slot < 2 ? 0 : kNobody;
}

// Every picture of a battle
void scene_rows(bool scene) {
    if (empires() || !on() || (g_row_of[0] == kNobody && g_row_of[1] == kNobody) || std::exchange(g_scene_rows, scene) == scene) return;
    if (scene) return rows_as_the_game();
    for (std::uint32_t i = 0; i < 2; ++i)
        if (g_row_of[i] != kNobody) style(g_row_of[i], kStyle[i]);
}
// One of them comes into a scene himself (0x1C7140), or is asked there for the moves of his own (0x2099C0, a step of its script): for that his row is his, else he had the body of somebody else. And he has the
// number of the character he is made after as the one of his moves, or the scene would take him for somebody who has its motions already
std::uint32_t in_scene(Cpu &c, std::uint32_t routine, std::uint32_t person, std::uint32_t record) {
    static bool inside = false;
    if (!g_scene_rows || inside || record - first_player() >= 2) return 0;
    const std::uint32_t row = ld8(record_at(record) + kRecordStyle), k = row == kStyle[0] ? g_row_of[0] : row == kStyle[1] ? g_row_of[1] : kNobody;
    if (k == kNobody) return 0;
    const std::uint32_t moves = ld32(here().characters) + person * here().character_size + 0x191, as = man(k).head.duel;
    inside = true;
    for (std::uint32_t i = 0; i < 2; ++i)
        if (g_row_of[i] != kNobody) style(g_row_of[i], kStyle[i]);
    st8(moves, static_cast<std::uint8_t>(as));
    Guest g(c);
    c.r[2] = (g.call(routine), g.w.r[2]);
    st8(moves, static_cast<std::uint8_t>(as));
    rows_as_the_game();
    inside = false;
    return c.r[31].w[0] | kReturn;
}

void figure_of(Cpu &c, std::uint32_t k) {
    k += kOfDw5;
    files(), swing(k, 0), no_weapons();
    for (std::uint32_t i = 0; i < kMostPlaces; ++i) st8(kCast + i, 0);
    st8(kCast, static_cast<std::uint8_t>(k + 1)), st8(kCastCount, 1);
    load_weapon(c, 0, k, 0);
}

// His figure on the select screen is about to be loaded: the same for a single one
void figure(Cpu &c, std::uint32_t record) {
    const std::uint32_t k = of_record(record);
    if (k == kNobody) return;
    files(), swing(k, costume(record)), style(k, kStyle[0]), st8(own(k) + kRecordStyle, kStyle[0]);
    if (!empires()) st8(c.r[19].w[0] + kRecordStyle, kStyle[0]);  // the record of the figure is a copy, made before this (with the table of moves as the disc has it, they stood there with their arms out: 1.30.2 and 1.30.3)
    no_weapons();
    if (!empires()) st8(kLeadCount, 0);
    const int found = empires() ? 0 : loot::level_shown(record);  // WEAPON LOOT: the one of his own he carries, or his plain one
    load_weapon(c, 0, k, weapon_of(found >= 0 ? static_cast<std::uint32_t>(found) : level_of(c, k)));
}

// The same with somebody else's body: only the moves and the weapon are theirs
std::uint32_t moves_in_menu(std::uint32_t kind) {
    const std::uint32_t k = which(kind, kKind);
    if (k == kNobody) return 0;
    files(), swing(k, 0), style(k, kStyle[0]);
    return kStyle[0];
}
void figure_armed(Cpu &c, std::uint32_t kind, int level) {
    const std::uint32_t k = which(kind, kKind);
    if (k == kNobody) return;
    st8(c.r[19].w[0] + kRecordStyle, static_cast<std::uint8_t>(moves_in_menu(kind))), st8(c.r[19].w[0] + game().record_weapon, static_cast<std::uint8_t>(kind));
    no_weapons(), load_weapon(c, 0, k, weapon_of(level >= 0 ? static_cast<std::uint32_t>(level) : level_of(c, k)));
}
void weapon_gone(Cpu &c) { weapons_go(c), no_weapons(); }
void weapon_now(Cpu &c, std::uint32_t kind, std::uint32_t level) {
    weapon_gone(c);
    if (const std::uint32_t k = which(kind, kKind); k != kNobody) load_weapon(c, 0, k, weapon_of(level)), weapons_came(c);
}
std::uint32_t picture_from(std::uint32_t kind, std::uint32_t tier) {
    const std::uint32_t k = which(kind, kKind);
    return k == kNobody ? 0 : sectors(k, man(k).head.pictures[2 + std::min(tier, 3u)]);
}

bool file(std::uint32_t &number) {
    const std::uint32_t n = (number & 0xFFFF) - kFirstFile, others = kOfDw5 * kFilesOfDw5, k = n < others ? n / kFilesOfDw5 : kOfDw5 + (n - others) / kFilesOfSw1;
    if ((number & 0xFFFF) < kFirstFile || k >= kMen || !on() || !present(k) || n - files_from(k) >= std::min<std::size_t>(man(k).files.size() / 2, numbered(k))) return false;
    number = (kFilesAt - game().files) / 8 + n;
    return true;
}

std::uint32_t file_now(std::uint32_t number) {
    std::uint32_t is = number;
    if (!file(is)) return 0;
    const std::uint32_t at = game().files + is * 8, sectors_ = (ld32(at + 4) + disc::kSector - 1) / disc::kSector, to = reserve::take(sectors_ * disc::kSector, 64);
    if (to) disc::read(ld32(at), sectors_, g_ram + to);
    return to;
}

// ---------------------------------------------------------------- the weapons

std::uint32_t weapons_wanted(Cpu &c) {  // 0x1C8F10: the models of all weapons in this battle are asked for
    if (!on()) return 0;
    no_weapons();
    for (std::uint32_t place = 0; empires() && place < kMostPlaces; ++place)
        if (const std::uint32_t k = in_place(place); k != kNobody) load_weapon(c, place, k, weapon_of(samurai::weapon_level(c, k - kOfDw5)));
    std::uint32_t has[2] = {kNobody, kNobody};
    for (std::uint32_t player = 0; !empires() && player < 2; ++player) {
        const std::uint32_t is = plays(player), k = fights(player);
        if (k != kNobody) {
            const int found = loot::in_battle(player, kKind + k);
            const std::uint32_t weapon = weapon_of(found >= 0 ? static_cast<std::uint32_t>(found) : level_of(c, k));
            has[player] = k * 4 + weapon;
            if (!player || has[0] != has[1]) load_weapon(c, player, k, weapon);
        } else if (is != kNobody && !(player && plays(0) == is)) load_weapon(c, player, is, 0);  // he carries somebody else's: his own plain one is for the scenes of the story
    }
    for (std::uint32_t i = 0; i < led(); ++i)
        if (const std::uint32_t k = in_place(2 + i); k != kNobody) load_weapon(c, 2 + i, k, weapon_of(ld8(kLeadWhich + i)));
    return 0;
}
void scene_weapons(Cpu &c) {
    no_weapons();
    for (std::uint32_t place = 0; place < kMostPlaces; ++place)
        if (const std::uint32_t k = in_place(place); k != kNobody) load_weapon(c, place, k, 0);
}
// Xtreme Legends has room on the card for what the two players carry, and no more. So as soon as somebody leads a squad with such a weapon the pictures at 0x3500 go there with every drawing of
// what has them, one after the other, as the game does it with the looks of all people: his, and the second player's where his lies there
bool sent_again(std::uint32_t place, std::uint32_t where) { return !empires() && led() && (place > 1 || where == 0x3500); }
// The packet for that: `picture` is a file of the disc (TIM2), `tex` what the game has made of it when it sent it once
void keep_packet(std::uint32_t place, std::uint32_t which, std::uint32_t picture, std::uint64_t tex) {
    const std::uint32_t dots = ld32(picture + 0x18), colours = ld32(picture + 0x14), head = ld16(picture + 0x1C), psm = static_cast<std::uint32_t>(tex >> 20) & 0x3F, sent = kSentAt + (place * 2 + which) * kSentSize;
    const std::uint32_t wide = ld16(picture + 0x24), high = ld16(picture + 0x26), size = 32 + 2 * (6 * 16 + 16) + dots + colours, at = reserve::take((size + 63) & ~63u, 64);
    st32(sent, at), st32(sent + 4, size / 16), st64(sent + 8, tex);
    if (!at || (dots | colours) & 15 || dots / 16 > 0x7000) return st32(sent, 0), void(std::fprintf(stderr, "[dw5] no packet for the picture of the weapon at place %u (%u and %u bytes)\n", place, dots, colours));
    std::uint32_t to = at;
    const auto four = [&](std::uint32_t a, std::uint32_t b, std::uint32_t d, std::uint32_t e) { st32(to, a), st32(to + 4, b), st32(to + 8, d), st32(to + 12, e), to += 16; };
    const auto reg = [&](std::uint64_t v, std::uint32_t which_) { st64(to, v), st64(to + 8, which_), to += 16; };
    const auto image = [&](std::uint32_t from, std::uint32_t n, std::uint32_t where, std::uint32_t row, std::uint32_t sort, std::uint32_t w, std::uint32_t h) {
        four(0x8000 | 5, 0x10000000, 0xE, 0);
        reg(0, 0x3F);
        reg(std::uint64_t{where} << 32 | std::uint64_t{row} << 48 | std::uint64_t{sort} << 56, 0x50), reg(0, 0x51), reg(std::uint64_t{w} | std::uint64_t{h} << 32, 0x52), reg(0, 0x53);
        four(0x8000 | n / 16, 0x08000000, 0, 0);
        copy(to, from, n), to += n;
    };
    four(0, 0, 0x11000000, 0x50000000 | (size / 16 - 1));  // wait for what is being drawn; then all of it goes to the card
    image(picture + 0x10 + head, dots, tex & 0x3FFF, static_cast<std::uint32_t>(tex >> 14) & 0x3F, psm, wide, high);
    image(picture + 0x10 + head + dots, colours, static_cast<std::uint32_t>(tex >> 37) & 0x3FFF, 1, 0, colours >= 1024 ? 16 : 8, colours >= 1024 ? 16 : colours / 32);
    four(0x8000 | 1, 0x10000000, 0xE, 0);
    reg(0, 0x3F);
    st32(sent + 4, (to - at) / 16), st32(at + 12, 0x50000000 | ((to - at) / 16 - 1));
}

// The picture of what is on the back, 256 by 128: the blocks 0x2E40 to 0x2EBF of the card's memory are empty in all 88 battles we have saved, 0x3500 to 0x353F too. That is room for
// half of the second player's: every other dot of a line. Okuni has nothing there, but an umbrella with such a picture
void back_came(Cpu &c, std::uint32_t at, std::uint32_t place) {
    const std::uint32_t picture = ld32(at + kBackPicture);
    if (!picture) return;
    const bool again = sent_again(place, place ? 0x3500 : 0x2E40);
    if (place && ld16(picture + 0x24) == 256) {
        const std::uint32_t dots = picture + 0x10 + ld16(picture + 0x1C), size = ld32(picture + 0x18);
        for (std::uint32_t i = 0; i < size / 2; ++i) st8(dots + i, ld8(dots + i * 2));
        for (std::uint32_t i = 0; i < 1024; i += 4) st32(dots + size / 2 + i, ld32(dots + size + i));
        st32(picture + 0x10, ld32(picture + 0x10) - size / 2), st32(picture + 0x18, size / 2), st16(picture + 0x24, 128);
    }
    Guest g(c);
    g.arg(0, picture), g.arg(1, place ? 0x3500 : 0x2E40), g.arg(2, place ? 0x3EB0 : 0x2EC0), g.arg(3, 0), g.arg(4, 0), g.call(game().picture_sent);
    st64(at + kBack, g.w.r[2].d[0]);
    if (!ld32(at + kBack + kPointer)) st64(at, g.w.r[2].d[0]), st64(at + kBlock, g.w.r[2].d[0]);  // nothing there: it is the one of the weapon itself, Okuni's umbrella
    if (again) keep_packet(place, 1, picture, g.w.r[2].d[0]);
    Guest f(c);
    f.arg(0, picture), f.call(game().freed);
    st32(at + kBackPicture, 0);
}
// Empires: a picture that is sent with the drawing. `which`: 0 his weapon's, 1 that of what is on his back (with nothing there it is the weapon's own, Okuni's umbrella)
void keep_picture(Cpu &c, std::uint32_t place, std::uint32_t which, std::uint32_t picture, std::uint32_t where, std::uint32_t colours) {
    const std::uint32_t at = weapon_at(place), room = kPicturesHere + place * kPictureEach + which * kPicturePlace;
    for (std::uint32_t i = 0; i < kPicturePlace; i += 4) st32(room + i, 0);
    if (!picture) return;
    Guest g(c);
    g.arg(0, room), g.arg(1, picture), g.arg(2, where), g.arg(3, colours), g.call(game().picture_kept);
    const std::uint64_t tex = g.w.r[2].d[0];
    if (!which) for (const std::uint32_t block : {0u, kBlock, kThird}) st64(at + block, tex);
    else if (st64(at + kBack, tex); !ld32(at + kBack + kPointer)) st64(at, tex), st64(at + kBlock, tex);
}
void picture_goes(Cpu &c, std::uint32_t block) {  // this block is about to be drawn
    if (!empires()) {
        if (!led()) return;
        // (the two pictures of a place may lie at the same one: what is on the back has the second, and so has the weapon itself when there is no model for the back, Okuni's umbrella)
        const std::uint32_t place = place_at(block), at = weapon_at(place), second = kSentAt + (place * 2 + 1) * kSentSize;
        const std::uint32_t sent = ld32(second) && (block == at + kBack || !ld32(at + kBack + kPointer)) ? second : kSentAt + place * 2 * kSentSize;
        if (!ld32(sent)) return;
        Guest g(c);
        g.arg(0, (here().packet + ld32(0x70003FF0) * 0x20) & 0x0FFFFFFF), g.arg(1, ld32(sent)), g.arg(2, ld32(sent + 4)), g.arg(3, 0), g.arg(4, 0), g.arg(5, 0), g.call(0x102DC0);
        return;
    }
    const std::uint32_t place = (block - kWeaponsHere) / kWeaponPlace, rooms = kPicturesHere + place * kPictureEach;
    if (block < kWeaponsHere || place >= kMostPlaces) return;
    const std::uint32_t which = ld64(block) == ld64(rooms + kPicturePlace + 0x110) && ld32(rooms + kPicturePlace + 0x118) ? 1 : 0, room = rooms + which * kPicturePlace;
    if (!ld32(room + 0x118)) return;
    Guest g(c);
    g.arg(0, (here().packet + ld32(0x70003FF0) * 0x20) & 0x0FFFFFFF), g.arg(1, room), g.call(game().picture_drawn);
}
bool on_back(std::uint32_t place) {  // has this player's weapon something for the back
    const std::uint32_t at = weapon_at(place), k = ld32(at + kWhose) - 1;
    return k < kMen && man(k).head.back[1][ld32(at + kWhich) & 3];
}
// Xtreme Legends: has the body of this player a second picture, which the game puts where that of the weapon goes? 27 of the 42 have one in their third and fourth costume, none of ours does
bool second_picture(std::uint32_t player) {
    if (empires() || player > 1) return false;
    const std::uint32_t body = ld8(record_at(of_player(player)) + kRecordBody), look = ld8(kLookOf + player * 8);
    return body < kinds::kGameBodies && look < 6 && ld16(kinds::kRows + body * kinds::kRowSize + 0x10 + look * 6) != guests::kXl.nothing;
}
// Then one of the two places for what is on the back (back_came) takes it, if nobody has that on his back
void room_beside(std::uint32_t place, std::uint32_t picture, std::uint32_t &where, std::uint32_t &colours) {
    static std::uint32_t taken = 0;  // by the first player's weapon
    if (!place) taken = 0;
    const std::uint32_t size = ld32(picture + 0x18);
    for (const std::uint32_t p : {place, place ^ 1u})
        if (!on_back(p) && !(taken >> p & 1) && size <= 0x4000) {
            where = p ? 0x3500 : 0x2E40, colours = p ? 0x3EB0 : 0x2EC0, taken |= 1u << p;
            std::fprintf(stderr, "[dw5] player %u wears a costume with two pictures, that of his weapon goes to %X\n", place + 1, where);
            return;
        }
    std::fprintf(stderr, "[dw5] no room for the picture of the weapon of player %u (%u bytes): his costume and his weapon share one\n", place + 1, size);
}
// The picture of a weapon goes where the game keeps the one of a player's second model (0x1CB1xx: 0x3400 and 0x3440 for the two players, the colours at 0x3D10 and
// 0x3D18). None of them has such a model, so his player's place is free
std::uint32_t weapons_came(Cpu &c) {  // 0x1C8EB0: they are in the memory
    for (std::uint32_t i = 0; !empires() && led() && i < (2 + kMostLeads) * 2 * kSentSize; i += 4) st32(kSentAt + i, 0);
    for (std::uint32_t place = 0; on() && place < places(); ++place) {
        const std::uint32_t at = weapon_at(place), picture = ld32(at + kPicture);
        if (empires()) {  // the picture stays in the memory and goes to the card whenever the weapon is drawn, all to the same place (picture_goes)
            keep_picture(c, place, 0, picture, 0x3400, 0x3D10), keep_picture(c, place, 1, ld32(at + kBackPicture), 0x2E40, 0x2EC0);
        } else if (picture) {
            std::uint32_t where = 0x3400 + place * 0x40, colours = 0x3D10 + place * 8;
            if (place > 1) where = 0x3500, colours = 0x3EB0;
            else if (second_picture(place)) room_beside(place, picture, where, colours);
            Guest h(c);
            h.arg(0, picture), h.arg(1, where), h.arg(2, colours), h.arg(3, 0), h.arg(4, 0);
            h.call(game().picture_sent);
            for (const std::uint32_t block : {0u, kBlock, kThird}) st64(at + block, h.w.r[2].d[0]);
            if (sent_again(place, where)) keep_packet(place, 0, picture, h.w.r[2].d[0]);
            Guest f(c);
            f.arg(0, picture), f.call(game().freed);
            st32(at + kPicture, 0);
        }
        if (!empires()) back_came(c, at, place);
        for (const std::uint32_t block : {0u, kBlock, kThird, kBack})
            if (ld32(at + block + kPointer)) {
                Guest g(c);
                g.arg(0, at + block), g.call(game().model_ready);
            }
    }
    return 0;
}
// The pieces of the weapon the editor of Empires has shown before this one: how many, and where they are
constexpr std::uint32_t kApart = kOfEmpires + kOfEditor + kOfEditorSize * 3 / 4, kMostApart = 24;
static_assert(kWeaponsHere + kMostPlaces * kWeaponPlace <= kOfEmpires + kOfEditor && kOfEmpires + kOfEditor + kOfEditorSize <= kPicturesHere && 4 + kMostApart * 4 <= kOfEditorSize / 4);
void free_apart(Cpu &c) {
    for (std::uint32_t i = 0, n = std::min(ld32(kApart), kMostApart); i < n; ++i) {
        Guest g(c);
        g.arg(0, ld32(kApart + 4 + i * 4)), g.call(game().freed);
    }
    st32(kApart, 0);
}
void weapon_in_editor(Cpu &c, std::uint32_t k) {
    free_apart(c);
    std::uint32_t n = 0;
    const auto keep = [&](std::uint32_t at) {
        if (ld32(at) && n < kMostApart) st32(kApart + 4 + n++ * 4, ld32(at));
    };
    for (const std::uint32_t block : {0u, kBlock, kThird, kBack}) keep(weapon_at(0) + block + kPointer), keep(weapon_at(0) + block + kParts);
    for (const std::uint32_t what : {kJoints, kPicture, kBackPicture}) keep(weapon_at(0) + what);
    st32(kApart, n);
    files(), swing(k + kOfDw5, 0), no_weapons();
    for (std::uint32_t i = 0; i < kMostPlaces; ++i) st8(kCast + i, 0);
    st8(kCast, static_cast<std::uint8_t>(k + kOfDw5 + 1)), st8(kCastCount, 1);
    load_weapon(c, 0, k + kOfDw5, 2), weapons_came(c);
}
std::uint32_t weapons_go(Cpu &c) {  // 0x1C8E30. Of all places, also of leaders a new battle has not any more
    if (empires() && on()) free_apart(c);
    const auto rooms = [] { return empires() ? kMostPlaces : 2 + kMostLeads; };
    for (std::uint32_t i = 0; !empires() && on() && i < (2 + kMostLeads) * 2; ++i)
        if (const std::uint32_t sent = kSentAt + i * kSentSize; ld32(sent)) {
            Guest g(c);
            g.arg(0, ld32(sent)), g.call(game().freed);
            st32(sent, 0);
        }
    for (std::uint32_t i = 0; on() && i < 4 * rooms(); ++i)
        for (const std::uint32_t part : {kPointer, kParts})
            if (const std::uint32_t at = weapon_at(i / 4) + (i % 4 == 2 ? kThird : i % 4 == 3 ? kBack : i % 4 * kBlock) + part; ld32(at)) {
                Guest g(c);
                g.arg(0, ld32(at)), g.call(game().freed);
                st32(at, 0);
            }
    for (std::uint32_t place = 0; on() && place < rooms(); ++place)
        for (const std::uint32_t what : {kJoints, kPicture, kBackPicture})  // (in XL the pictures have been given back at once)
            if (const std::uint32_t at = weapon_at(place) + what; ld32(at)) {
                Guest g(c);
                g.arg(0, ld32(at)), g.call(game().freed);
                st32(at, 0);
            }
    return 0;
}
std::uint32_t weapon_given(Cpu &c) {  // 0x1CF0BC: v1 the weapon's values, a1 what is drawn, which has just got its weapon
    const std::uint32_t item = (c.r[3].w[0] - kAllItems) / kItemSize, body = c.r[5].w[0], k = which(item, kGameItems, kLevels);
    if (c.r[3].w[0] < kAllItems || k == kNobody) return 0;
    const std::uint32_t weapon = weapon_of(item % kLevels);
    std::uint32_t at = 0;
    for (std::uint32_t place = 0; place < places(); ++place)
        if (ld32(weapon_at(place) + kWhose) == k + 1 && (!at || (ld32(at + kWhich) != weapon && ld32(weapon_at(place) + kWhich) == weapon))) at = weapon_at(place);  // (two players may have two of them)
    if (const std::uint32_t who = c.r[20].w[0]; c.r[31].w[0] == 0x1CEA80 && !empires() && led() && who < people())  // (then s4 is who)
        if (const std::uint32_t i = ld32(character(who) + 0x19C) - first_player() < 2 ? kNobody : lead_of(character(who)); i != kNobody && in_place(2 + i) == k) at = weapon_at(2 + i);
    if (!at || ld32(at + kWhich) != weapon) std::fprintf(stderr, "[dw5] %s gets weapon %u, which is not loaded (%u is)\n", man(k).head.name, weapon, at ? ld32(at + kWhich) : 99u);
    for (std::uint32_t side = 0; side < 2; ++side) {
        const std::uint32_t block = at + side * kBlock;
        st32(body + game().held + 8 + side * 4, at && ld32(block + kPointer) ? block : 0), st32(body + game().held + side * 4, at ? at + kBoxes + side * 24 : 0);
    }
    return 0;
}

// In a scene everybody gets what he holds anew in every picture, by two numbers of models that the scene has taken out of the row of his weapon (the first two bytes). In the rows of ours these are not theirs:
// up to 1.29 they held arrows or claws there. What a scene puts into their hands for itself has other numbers and stays. `entry` is what the scene knows of him, `drawn` what he is drawn with
void hands_in_scene(std::uint32_t entry, std::uint32_t drawn, std::uint32_t person) {
    const std::uint32_t body = ld32(drawn + 0x34), a = ld8(entry + 2), b = ld8(entry + 3);
    if (!on() || !body || (a == 0xFF && b == 0xFF)) return;
    const std::uint32_t record = ld32(character(person) + 0x19C), player = empires() ? kNobody : record - first_player(), k = of_record(record), has = player < 2 ? fights(player) : empires() ? armed(record) : k;
    if (k == kNobody && has == kNobody) return;
    bool his = false;
    for (const std::uint32_t who : {k, has})  // his own, or the one he carries
        for (std::uint32_t i = 0; who != kNobody && i < kLevels; ++i) {
            const std::uint8_t *row = man(who).head.items + i * kItemSize;
            his |= (row[0] == a && row[1] == b) || (row[1] == a && row[0] == b);
        }
    const bool alone = player < 2 && ld32(weapon_at(player) + kWhose);  // what he has with him lies in his own place, unless both players have the same
    for (std::uint32_t place = alone ? player : 0; his && place < (alone ? player + 1 : places()); ++place)
        if (const std::uint32_t at = weapon_at(place); alone || (ld32(at + kWhose) && (ld32(at + kWhose) == k + 1 || ld32(at + kWhose) == has + 1))) {
            for (std::uint32_t side = 0; side < 2; ++side) st32(body + game().held + 8 + side * 4, ld32(at + side * kBlock + kPointer) ? at + side * kBlock : 0);
            return;
        }
}

// Whose weapon this is, by the model in the right hand
std::uint32_t whose(std::uint32_t block) {
    for (std::uint32_t place = 0; place < places(); ++place)
        if (block == weapon_at(place) && on() && ld32(block + kPointer)) return ld32(block + kWhose) - 1;
    return kNobody;
}

// ---------------------------------------------------------------- what attacks throw

// 0x362B08 points at the table, 48 bytes each, 63 in the game. Theirs follow from the number 0x40 on, in a copy
std::uint32_t thrown_read(Cpu &) {  // 0x1E26F4: the table has been read
    if (!on() || !ld32(game().thrown)) return 0;
    copy(kAllThrown, ld32(game().thrown), kGameThrown * kThrownSize);
    for (std::uint32_t i = 0; i < kThrownSize; i += 4) st32(kAllThrown + kGameThrown * kThrownSize + i, 0);
    for (std::uint32_t i = (kGameThrown + 1) * kThrownSize; i < 256 * kThrownSize; i += 4) st32(kAllThrown + i, 0);
    for (std::uint32_t k = 0; k < kOfDw5; ++k) put(kAllThrown + (kFirstThrown + k * kMostThrown) * kThrownSize, man(k).head.thrown, kMostThrown * kThrownSize);
    for (std::uint32_t i = 0; i < 64; ++i) st8(kStarted + i, 0);
    st32(game().thrown, kAllThrown);
    for (std::uint32_t place = 0; place < places(); ++place) player_throws(place);
    swmoves::forget();
    return 0;
}

// One of them begins at a bone of somebody. As 0x1C7100 of DW5 does it, which every attack of DW5 goes through: along the way he looks or away from him
void begin(Cpu &c, std::uint32_t who, std::uint32_t what, std::uint32_t bone, bool away) {
    const std::uint32_t man = character(who), drawn = ld8(man + 0x196), now = ld32(0x70003FF0) & 1;
    if (drawn == 0xFF) return;
    const std::uint32_t body = drawing_records() + drawn * kDrawnSize, page = ld8(body + 0x2C + (now ^ 1)) ? now ^ 1 : now;
    const std::uint32_t row = kAllThrown + what * kThrownSize, flags = ld32(row + 0x20), how = ld8(row + 0x2C);  // how: of Samurai Warriors only (mods/build_sw1.py, thrown)
    if (how & 2) bone = 34;  // the breast: the cannon on his back hangs there
    const std::uint32_t at = ld32(ld32(body + 0x10) + bone * 0x90 + page * 4 + 0x80) + 0x30;
    Guest g(c), side(c);
    side.arg(0, who);
    const std::uint32_t whose_side = side.call(game().side_of), pos = g.scratch, angles = pos + 16;
    const float x = f32(at) - f32(man), y = f32(at + 4) - (flags & 1 ? 30.f : 0.f) - f32(man + 4), z = f32(at + 8) - f32(man + 8);
    put_f(pos, f32(at)), put_f(pos + 4, f32(man + 4) + y), put_f(pos + 8, f32(at + 8)), put_f(pos + 12, 1);
    put_f(angles, std::atan2(-y, std::hypot(x, z))), put_f(angles + 4, away ? std::atan2(x, z) : f32(man + 0x84)), st32(angles + 8, 0), st32(angles + 12, 0);
    if (how & 3) {  // it goes where the bone points, and begins that far out on it
        const auto axis = [&](std::uint32_t n, std::uint32_t i) { return f32(at - 0x30 + 16 * n + 4 * i); };
        const float out = how & 2 ? 67.0f : static_cast<float>(ld8(row + 0x2D)), up = how & 2 ? 49.0f : 0.0f;
        for (std::uint32_t i = 0; i < 3; ++i) put_f(pos + 4 * i, f32(at + 4 * i) + axis(0, i) * out + axis(1, i) * up);
        put_f(angles, std::atan2(-axis(0, 1), std::hypot(axis(0, 0), axis(0, 2)))), put_f(angles + 4, std::atan2(axis(0, 0), axis(0, 2)));
    } else if (how) {
        const auto turn = [&](std::uint32_t i) { return static_cast<float>(static_cast<std::int8_t>(ld8(row + i))) * 0.0174532925f; };
        const float yaw = (away ? std::atan2(x, z) : f32(man + 0x84)) + turn(0x2E), out = static_cast<float>(ld8(row + 0x2D));
        put_f(pos, f32(at) + std::sin(yaw) * out), put_f(pos + 8, f32(at + 8) + std::cos(yaw) * out);
        put_f(angles, turn(0x2F)), put_f(angles + 4, std::remainder(yaw, 6.28318531f));
    }
    g.arg(0, pos), g.arg(1, man), g.arg(2, angles), g.arg(3, who), g.arg(4, what), g.arg(5, whose_side);
    g.call(game().throws);
}

std::uint32_t thrown_from(Cpu &c) {  // 0x1BA770: a0 is in the pictures of his attack in which it throws something
    const std::uint32_t who = c.r[4].w[0], person = character(who), attack = ld32(person + 0x60), move = ld16(person + 0x40);
    std::uint32_t what = ld8(attack + 0x1A), k = kNobody;
    if (what >= kPlayerThrown && what != 0xFF && on()) {  // the file has the numbers XL's first player has
        k = armed_as(person);
        const std::uint32_t player = ld32(person + 0x19C) - first_player(), i = !empires() && player > 1 && k != kNobody ? lead_of(person) : kNobody, place = empires() ? place_of(k) : i != kNobody ? 2 + i : player;
        if (k == kNobody || place == kNobody || what - kPlayerThrown >= throws_many(place)) return 0;
        what += throws_from(place) - kPlayerThrown;
    }
    else k = thrower(what);
    if (k == kNobody || move < 150 || move > 255) return 0;
    const std::uint8_t *t = man(k).thrown_from(move);
    for (std::uint32_t i = 0; i < (t[1] & 7u); ++i) begin(c, who, what, t[2 + i], t[1] >> 7);
    set(c.r[2], ld32(kAllThrown + what * kThrownSize + 0x20) & 0x400);
    return c.r[31].w[0] | kReturn;
}

// ---------------------------------------------------------------- the voices
//
// Whom a voice belongs to is a number up to 49 in many tables of the game, so they have none of their own: they speak in the place of an edited officer, and what that one
// would say or cry is asked for here, from the hooks of dw4ce_officers.cpp and dw4ce_figures.cpp

std::uint32_t speaker(std::uint32_t voice) {
    for (std::uint32_t player = 0; player < 2 && on(); ++player)
        if (const std::uint32_t k = plays(player); k != kNobody && ld8(own(k) + kRecordVoice) == voice) return k;
    return kNobody;
}
bool speaks(std::uint32_t voice) { return speaker(voice) != kNobody; }
void voices(bool man_taken, bool woman_taken) {
    bool taken[2] = {man_taken, woman_taken};
    for (std::uint32_t player = 0; player < 2 && on(); ++player) {
        const std::uint32_t k = plays_first(player);
        if (k == kNobody) continue;
        std::uint32_t voice = man(k).head.woman;
        if (taken[voice]) voice ^= 1;
        taken[voice] = true;
        in_record(player, kRecordVoice, kVoice + voice);
    }
}
std::uint32_t recording(Cpu &c, std::uint32_t k, std::uint32_t number) {  // a2: where the game wants to know in which file, from where and how much
    const std::uint32_t i = (number - man(k).head.first) * 2, out = c.r[6].w[0];
    if (i >= man(k).files.size()) return 0;
    if (std::getenv("DW4_DW5_LOG")) std::fprintf(stderr, "[voice] %llu: recording %u of %s, %u bytes\n", static_cast<unsigned long long>(frame_count()), i / 2, man(k).head.name, man(k).files[i + 1]);
    st32(out, kSectors + k * kSectorsEach), st32(out + 4, man(k).files[i]), st32(out + 8, man(k).files[i + 1]);
    return c.r[31].w[0] | kReturn;
}
std::uint32_t cries(Cpu &c, std::uint32_t voice, std::uint32_t part) {
    const std::uint32_t k = speaker(voice);
    return k == kNobody ? 0 : recording(c, k, man(k).head.cries[part]);
}
std::uint32_t line(Cpu &c, std::uint32_t number) {
    const bool others = number >= kPlayerLine && number < kPlayerLine + 2 * kPlayerLines && on();
    const std::uint32_t k = others ? plays((number - kPlayerLine) / kPlayerLines) : number < kPlayerLine ? which(number, kFirstLine, kLinesEach) : kNobody, n = others ? (number - kPlayerLine) % kPlayerLines : (number - kFirstLine) % kLinesEach;
    return k != kNobody && n < kLines && man(k).head.lines[n][0] ? recording(c, k, man(k).head.lines[n][1]) : 0;
}
std::uint32_t text_of(std::uint32_t k, std::uint32_t n) {  // each line has a place in our memory
    const Head &h = man(k).head;
    const std::uint32_t at = kSaid + k * kSaidEach + h.lines[n][0];
    std::string text = h.texts + h.lines[n][0];
    if (const std::size_t mark = text.rfind('@'); k >= kOfDw5 && mark != std::string::npos)  // which recording: by the player there
        text = text.substr(0, mark + 1) + std::to_string(kPlayerLine + (plays(0) == k ? 0 : kPlayerLines) + n);
    put(at, text.c_str(), static_cast<std::uint32_t>(text.size() + 1));
    return at;
}
// Empires has the number and the size of the recording behind each text, and its voices are for all officers: there the one who speaks is known by his record (dw4ce_empires_samurai.cpp)
constexpr std::uint32_t kSaidByThem = 0x5A000000;
bool sentence(std::uint32_t samurai, std::uint32_t n, std::uint32_t at) {
    const std::uint32_t k = kOfDw5 + samurai;
    if (!on() || n >= kLines || !man(k).head.lines[n][0]) return false;
    const Head &h = man(k).head;
    std::string text = h.texts + h.lines[n][0];
    if (const std::size_t mark = text.rfind('@'); mark != std::string::npos) text.resize(mark);
    const std::uint32_t size = static_cast<std::uint32_t>(text.size() + 1), i = (h.lines[n][1] - h.first) * 2, words = (at + size + 3) & ~3u;
    put(at, text.c_str(), size);
    st32(words, kSaidByThem + samurai * 64 + n), st32(words + 4, i < man(k).files.size() ? man(k).files[i + 1] : 0);
    return true;
}
std::uint32_t spoken(Cpu &c, std::uint32_t number) {
    const std::uint32_t k = (number - kSaidByThem) / 64, n = number % 64;
    return number >= kSaidByThem && k < kOfSw1 && n < kLines && on() ? recording(c, kOfDw5 + k, man(kOfDw5 + k).head.lines[n][1]) : 0;
}
std::uint32_t cries_of(Cpu &c, std::uint32_t samurai, std::uint32_t part) { return recording(c, kOfDw5 + samurai, man(kOfDw5 + samurai).head.cries[part]); }
std::uint32_t duel_line(std::uint32_t voice) { return text_of(speaker(voice), kLines - 1); }
void listed(std::uint32_t voice, const std::uint32_t (&lists)[3]) {  // the addresses of his texts, list by list
    const std::uint32_t k = speaker(voice);
    for (std::uint32_t list = 0, i = 0; k != kNobody && list < 3; ++list)
        for (std::uint32_t n = 0; n < man(k).head.counts[list]; ++n, ++i)
            if (lists[list] && man(k).head.lines[i][0]) st32(lists[list] + n * 4, text_of(k, i));
}

// A duel takes the stances and the cameras by the kind of weapon, out of tables for the game's own kinds. DW5 has no duels, so there is nothing of theirs: one of DW4's
// stands in, whose weapon is like his
std::uint32_t duel_stance(Cpu &c) {  // 0x224490, 0x224550: a1 the kind
    if (const std::uint32_t k = which(c.r[5].w[0], kKind); k != kNobody) set(c.r[5], man(k).head.duel);
    return 0;
}

// 0x19A650: the sound of a move, a0 the bank (2 the first player, 12 the second, 3 everybody else), a1 which. From 0x100 on it is one of his own, behind his cries (build_sw1.py)
std::uint32_t swing(Cpu &c) {
    static const bool silent = std::getenv("DW4_SWING") && *std::getenv("DW4_SWING") == '0';  // for tests: the same run without them
    if (silent && (c.r[4].w[0] == 2 || c.r[4].w[0] == 12)) return set(c.r[5], 0x3FF), 0;
    if (c.r[5].w[0] < 0x100) return 0;
    // (they lie behind his own cries: somebody else with his weapon has the sound everybody has)
    if (const std::uint32_t bank = c.r[4].w[0]; (bank == 2 || bank == 12) && plays(bank == 12) == fights(bank == 12)) set(c.r[4], ld32((empires() ? 0x3C7E40 : 0x3623B8) + (bank == 12 ? 4 : 0))), set(c.r[5], c.r[5].w[0] - 0x100);
    else set(c.r[5], 1);
    return 0;
}

// 0x20E610 in Xtreme Legends, 0x20ADB4 in Empires
std::uint32_t scene_hands(Cpu &c) {
    if (empires()) hands_in_scene(c.r[17].w[0], c.r[19].w[0], c.r[18].w[0]);
    else hands_in_scene(c.r[19].w[0], c.r[16].w[0], c.r[21].w[0]);
    return 0;
}

std::uint32_t duel_camera(Cpu &c) {  // 0x20827C, 0x2082DC, and 0x20DAC0 for the motions of the stances (file 0xA9A + kind, there are 47): v0 the kind
    if (const std::uint32_t k = which(c.r[2].w[0], kKind); k != kNobody) set(c.r[2], man(k).head.duel);
    return 0;
}

// ---------------------------------------------------------------- names and pictures

// 0x145CF0: the name of a weapon, a0 the kind, a1 which of its five. The game has names for 47 kinds and texts behind them
std::uint32_t weapon_named(Cpu &c) {
    const std::uint32_t k = which(c.r[4].w[0], kKind), n = c.r[5].w[0];
    if (k == kNobody || n >= kWeaponNames) return 0;
    const std::uint32_t at = kSaid + k * kSaidEach + kTextRoom + n * kWeaponName;
    put(at, man(k).head.weapon_names[n], kWeaponName);
    set(c.r[2], at);
    return c.r[31].w[0] | kReturn;
}

// 0x1377A8: the picture of all names has been loaded, to v0, and is about to go to video memory: 512 dots wide, two in a byte, a name has 128 x 20 and two of the four
// bits, the other two are another name's. Behind the 342 of the game ten are empty; theirs go into the first of them. Four of them are in DW4 as well, as officers without
// a face: their names are there. The others are written with the game's letters, as 0x138C60 does it for the names of edited officers, as wide apart as in the picture
std::uint32_t names_loaded(Cpu &c) {
    constexpr std::uint32_t kLetters = 0x300980, kWidths = 0x300600, kWide = 512, kNamePointers = 0x3345B0, kGameNames = 286;
    const std::uint32_t file = c.r[2].w[0];
    if (!on() || empires() || ld32(file) != 0x324D4954 || ld16(file + 0x24) != kWide) return 0;
    for (std::uint32_t k = 0; k < kOfDw5; ++k) {
        if (!present(k)) continue;
        std::uint32_t along = 0;
        const std::uint32_t name = kName + k, cell = name / 2;
        std::uint32_t same = 0;
        const auto alike = [&](std::uint32_t text) {
            for (const char *s = man(k).head.name;; ++s, ++text)
                if (ld8(text) != static_cast<std::uint8_t>(*s)) return false;
                else if (!*s) return true;
        };
        while (same < kGameNames && !(ld32(kNamePointers + same * 4) && alike(ld32(kNamePointers + same * 4)))) ++same;
        for (std::uint32_t i = 0; same < kGameNames && i < 128 * 20; ++i) {
            const auto dot = [&](std::uint32_t n) { return ((n / 8 * 20 + i / 128) * kWide) + n / 2 % 4 * 128 + i % 128; };
            const std::uint32_t from = dot(same), to = dot(name), ink = ld8(file + 0x40 + from / 2) >> ((from & 1) * 4 + (same & 1) * 2) & 3;
            st8(file + 0x40 + to / 2, static_cast<std::uint8_t>(ld8(file + 0x40 + to / 2) | ink << ((to & 1) * 4 + (name & 1) * 2)));
        }
        for (const char *s = man(k).head.name; *s && along <= 112 && same == kGameNames; ++s) {
            const std::uint32_t letter = static_cast<std::uint8_t>(*s) - 32u;
            for (std::uint32_t i = 0; i < 320; ++i) {
                const std::uint32_t x = cell % 4 * 128 + along + i % 16, two = ld8(kLetters + letter * 160 + i / 2), ink = std::min<std::uint32_t>(i & 1 ? two >> 4 : two & 15, 3);
                const std::uint32_t at = file + 0x40 + ((cell / 4 * 20 + i / 16) * kWide + x) / 2, by = (x & 1) * 4 + (name & 1) * 2;
                st8(at, static_cast<std::uint8_t>(ld8(at) | ink << by));
            }
            along += ld32(kWidths + letter * 4) + (*s == ' ' ? 3 : 1);
        }
    }
    return 0;
}

// The names of the others: behind the 36 the game paints itself (0x160 to 0x183, one a place) their picture has room for 60 more lines, that is twelve places with two names each,
// as the large picture has them. For the game they are names of the large picture 36 places on, and where the picture is is put right afterwards
constexpr std::uint32_t kNamesAt = 0x38C0, kNamesAs = 72;
static_assert(kNamesAs + kOfSw1 + kLentNames <= 96);
// The game paints names with the letters it writes texts with, which are larger and heavier than those in its picture of all names: beside the names of its own characters theirs stood out, a line
// higher and a line lower (the owner saw it at Hanzo's, in Empires' VS MODE). So they are put together from the letters of that picture, which has each of them somewhere: in which name, from which column
// on and how wide (the same in both games); and, in hundredths of a dot, how much is free before and behind a letter, worked out from the gaps in all names of the game
struct Cut { char letter; std::uint16_t name; std::uint8_t x, wide; std::int16_t before, behind; };
constexpr Cut kCuts[] = {
    {'G', 1, 0, 13, 120, 102}, {'H', 20, 1, 11, 120, 181}, {'I', 316, 1, 2, 120, 184}, {'K', 57, 0, 11, 120, 87}, {'M', 19, 1, 14, 120, 179}, {'N', 89, 1, 11, 120, 176},
    {'O', 338, 61, 13, 120, 102}, {'R', 36, 44, 11, 120, 101}, {'S', 15, 0, 11, 120, 121}, {'T', 189, 0, 11, 120, 64}, {'Y', 41, 0, 12, 120, -3}, {'a', 1, 27, 10, 94, 34},
    {'b', 302, 54, 10, 138, 94}, {'c', 300, 23, 9, 58, 82}, {'d', 306, 24, 10, 60, 117}, {'e', 30, 24, 10, 54, 117}, {'g', 10, 37, 10, 64, 110}, {'h', 3, 31, 9, 109, 158},
    {'i', 14, 62, 2, 157, 171}, {'j', 92, 106, 5, -171, 146}, {'k', 121, 72, 9, 21, 47}, {'m', 23, 19, 14, 135, 132}, {'n', 1, 38, 10, 116, 149}, {'o', 11, 68, 11, 69, 79},
    {'r', 94, 86, 6, 116, 42}, {'s', 292, 39, 9, 57, 86}, {'t', 307, 89, 6, 26, 79}, {'u', 1, 15, 9, 111, 150}, {'y', 306, 35, 10, 25, 47}, {'z', 312, 43, 9, 68, 35}};
bool cut_name(const char *text, std::uint8_t *ink) {  // 128 x 20, 0 to 3 each. False when a letter is not there or the picture is not: then it is painted as the game does
    constexpr std::uint32_t kWide = 512, kHigh = 896, kHead = 0x40, kSize = kHead + kWide * kHigh / 2;
    static std::vector<std::uint8_t> pictures[2];
    static bool asked[2];
    std::vector<std::uint8_t> &picture = pictures[empires()];
    if (!std::exchange(asked[empires()], true)) {
        const std::uint32_t at = game().files + (empires() ? 7 : 0) * 8, size = ld32(at + 4);
        picture.resize((std::max(size, kSize + 0u) + disc::kSector - 1) / disc::kSector * disc::kSector);
        const bool good = size >= kSize && size < 0x100000 && disc::read(ld32(at), static_cast<std::uint32_t>(picture.size() / disc::kSector), picture.data()) && !std::memcmp(picture.data(), "TIM2", 4) &&
                          picture[0x24] + picture[0x25] * 256u == kWide && picture[0x26] + picture[0x27] * 256u == kHigh;
        std::fprintf(stderr, good ? "[dw5] their names are written with the letters of the picture of all names\n" : "[dw5] the picture of all names was not found: names are painted with the letters of texts\n");
        if (!good) picture.clear();
    }
    const auto of = [](char c) { return std::find_if(std::begin(kCuts), std::end(kCuts), [&](const Cut &k) { return k.letter == c; }); };
    std::memset(ink, 0, 128 * 20);
    if (picture.empty()) return false;
    std::int32_t along = 0;
    for (const char *s = text; *s; ++s) {
        const Cut *const k = of(*s);
        if (k == std::end(kCuts)) return false;
        if (s != text) along += (of(s[-1])->behind + k->before + 50) / 100;  // (never below 0 together)
        else along = std::strchr("HIMNR", *s) ? 1 : 0;  // as the names of the game begin
        if (along + k->wide > 128) return false;
        const std::uint32_t cell = k->name / 2u;
        for (std::uint32_t y = 0; y < 20; ++y)
            for (std::uint32_t x = 0; x < k->wide; ++x) {
                const std::uint32_t dot = (cell / 4 * 20 + y) * kWide + cell % 4 * 128 + k->x + x;
                std::uint8_t &to = ink[y * 128 + static_cast<std::uint32_t>(along) + x];
                to = std::max(to, static_cast<std::uint8_t>(picture[kHead + dot / 2] >> ((dot & 1) * 4 + (k->name & 1) * 2) & 3));
            }
        along += k->wide;
    }
    return true;
}
void paint_names(const Cpu &c, std::uint32_t first, const char *one, const char *other) {
    const std::uint32_t kLetters = game().letters, kWidths = game().widths, kRoom = game().name_room;
    for (std::uint32_t i = 0; i < 0x500; i += 4) st32(kRoom + i, 0);
    for (std::uint32_t half = 0; half < 2; ++half) {
        const char *const text = half ? other : one;
        static std::uint8_t cut[128 * 20];
        if (text && cut_name(text, cut)) {
            for (std::uint32_t i = 0; i < sizeof cut; ++i)
                if (cut[i]) st8(kRoom + i / 2, static_cast<std::uint8_t>(ld8(kRoom + i / 2) | cut[i] << ((i & 1) * 4 + half * 2)));
            continue;
        }
        std::uint32_t along = 0;
        for (const char *s = text; s && *s && along <= 112; ++s) {
            const std::uint32_t letter = static_cast<std::uint8_t>(*s) - 32u;
            for (std::uint32_t i = 0; i < 320; ++i) {
                const std::uint32_t x = along + i % 16, two = ld8(kLetters + letter * 160 + i / 2), ink = std::min<std::uint32_t>(i & 1 ? two >> 4 : two & 15, 3), at = kRoom + i / 16 * 64 + x / 2;
                st8(at, static_cast<std::uint8_t>(ld8(at) | ink << ((x & 1) * 4 + half * 2)));
            }
            along += ld32(kWidths + letter * 4) + (*s == ' ' ? 3 : 1);
        }
    }
    Guest g(c);
    g.arg(0, kRoom), g.arg(1, kNamesAt), g.arg(2, 8), g.arg(3, 0x14), g.arg(4, first / 2 % 4 * 128), g.arg(5, (kNamesAs / 2 + first / 2) / 4 * 20), g.arg(6, 128), g.arg(7, 20);
    g.call(game().picture_part);
}
const char *last_name() { return on() && present(kMen - 1) ? man(kMen - 1).head.name : nullptr; }
std::uint32_t names_painted(Cpu &c) {  // 0x138C60: a0 one of the 36; with the last of them ours
    if (c.r[4].w[0] != 0x183 || !on()) return 0;
    const auto of = [](std::uint32_t k) { return k < kOfSw1 && present(kOfDw5 + k) ? man(kOfDw5 + k).head.name : nullptr; };
    for (std::uint32_t j = 0; j < kOfSw1; j += 2) paint_names(c, j, of(j), of(j + 1));
    return 0;
}
std::uint32_t name_drawn(Cpu &c, std::uint32_t routine, std::uint32_t two) {  // 0x1386B0, 0x138830, 0x1389A0, 0x138B20: a0 the packet, a1 the name. Empires 0x1389B0 (two): a0 and a1 two packets, for the letters and their shadow, a2 the name
    const std::uint32_t name = c.r[5 + two].w[0], k = of_name(name);
    const bool lent = name - kLentName < kLentNames && running() == Game::Xl;
    if (!lent && (k == kNobody || k < kOfDw5)) return 0;
    const std::uint32_t as = kNamesAs + name - kSamuraiName;
    const std::uint64_t large = ld64(game().name_picture + (as & 1) * 8), ours = (large & ~(0x3FFFull | 0xFull << 30)) | kNamesAt | 8ull << 30;
    Guest g(c);
    g.arg(static_cast<int>(1 + two), as), g.call(routine);
    for (std::uint32_t k = 0; k <= two; ++k)
        for (std::uint32_t i = 0, packet = c.r[4 + k].w[0]; i < 0xC0; i += 8)
            if (ld64(packet + i) == large) st64(packet + i, ours);
    return c.r[31].w[0] | kReturn;
}

void xtreme_kept(std::uint8_t *to) {
    for (std::uint32_t i = 0; i < kXtremeKept; ++i) to[i] = on() ? static_cast<std::uint8_t>(ld8(kGained + (kOfDw5 + i / 24) * kGainedPlace + kGainedSize + i % 24)) : std::uint8_t{};
}
void xtreme_keep(const std::uint8_t *from) {
    for (std::uint32_t k = 0; k < kOfSw1 && on(); ++k)
        if (from[k * 24]) put(kGained + (kOfDw5 + k) * kGainedPlace + kGainedSize, from + k * 24, 24);  // nothing kept: as he is
}

// The results have the pictures of a kind's five weapons larger, as one part of the seventh archive (0x130930, from dw4ce_officer_painting.cpp)
bool weapons_shown(Cpu &c) {
    constexpr std::uint32_t kArchive = 7, kPackSectors = 97;
    const std::uint32_t k = c.r[4].w[0] == kArchive && c.r[5].w[0] % kPackSectors == 0 ? which(c.r[5].w[0] / kPackSectors, kKind) : kNobody;
    if (k == kNobody) return false;
    set(c.r[5], sectors(k, man(k).head.pictures[6]) - ld32(game().files + kArchive * 8));
    return true;
}

// 0x130B70 (Empires 0x131010, and there it is the 13th): a part of an archive to a place, a0 the archive, a2 from which sector of it on. The sixth has the pictures of all weapons, 8 sectors each, five of a kind
std::uint32_t weapon_picture(Cpu &c) {
    constexpr std::uint32_t kPictureSectors = 8;
    const std::uint32_t kArchive = empires() ? 0xD : 6;
    const std::uint32_t number = c.r[6].w[0] / kPictureSectors, k = c.r[4].w[0] == kArchive ? which(number, kKind * kWeaponNames, kWeaponNames) : kNobody;
    if (k == kNobody) return 0;
    set(c.r[6], sectors(k, man(k).head.pictures[2 + std::min(number % kWeaponNames, 3u)]) - ld32(game().files + kArchive * 8));
    return 0;
}

// Their portraits go the way of those of dw4ce_looks.cpp, with numbers behind theirs. The game asks for one by the number of the body
std::uint32_t face(std::uint32_t body) {
    const std::uint32_t k = which(body, kBody);
    return k == kNobody ? 0 : kFace + k;
}
std::uint32_t eyes(std::uint32_t face) {
    const std::uint32_t k = which(face, kFace);
    return k == kNobody ? 0 : man(k).head.eyes;
}
std::uint32_t bar_face(std::uint32_t face) {  // the one of the life bar: from the side, with his name in brush writing
    const std::uint32_t k = which(face, kFace);
    return k == kNobody ? face : kFace + kMen + k;
}
const std::uint8_t *portrait(std::uint32_t face) {  // 256 colours and 64 x 80 dots; the one of the life bar lies behind the other
    constexpr std::uint32_t kSize = 0x400 + 64 * 80;
    const std::uint32_t k = which(face, kFace), bar = which(face, kFace + kMen);
    return k != kNobody ? man(k).portrait.data() : bar != kNobody ? man(bar).portrait.data() + kSize : nullptr;
}
// The picture of the row Samurai on the select screen (sw1_row.bin, from sw1/makerow.py): 192 x 192 dots in 16 colours like those of the kingdoms, then the colours
std::uint32_t row_picture() {
    static const std::vector<std::uint8_t> file = [] {
        std::vector<std::uint8_t> all(kRowPictureSize);
        std::FILE *in = os::open(g_options.game_dir + "/sw1_row.bin", "rb");
        if (!in || std::fread(all.data(), 1, all.size(), in) != all.size()) all.clear();
        if (in) std::fclose(in);
        return all;
    }();
    for (std::uint32_t i = 0; i < file.size(); ++i) st8(kRowPicture + i, file[i]);
    return file.empty() ? 0 : kRowPicture;
}

std::uint32_t painting_from(std::uint32_t samurai) {
    const std::uint32_t k = kOfDw5 + samurai;
    return kSectors + k * kSectorsEach + man(k).files[(man(k).head.pictures[1] - man(k).head.first) * 2];
}
const std::vector<std::uint8_t> *painting(std::uint32_t face) {
    const std::uint32_t k = which(face, kFace);
    return k == kNobody ? nullptr : &man(k).painting;
}

constexpr std::uint32_t kEmptyPainting = 44, kPaintings = 0x48D820, kPaintingPlace = 0x50, kPaintWide = 448, kPaintHigh = 336;
const std::uint8_t *narrow_name_of(std::uint32_t samurai) { return man(kOfDw5 + samurai).portrait.data() + 2 * (0x400 + 64 * 80) + kPaintWide * kPaintHigh * 4; }
// His name in the narrow letters of the versus screen and the rankings, behind the large painting; the large one, then the small one
const std::uint8_t *narrow_name(std::uint32_t name) {
    const std::uint32_t k = of_name(name);
    return k == kNobody || !on() ? nullptr : man(k).portrait.data() + 2 * (0x400 + 64 * 80) + kPaintWide * kPaintHigh * 4;
}

void test_rankings() {
    static const bool ranked = std::getenv("DW4_RANKED") != nullptr;  // each of them stands in every ranking of the challenges, from the second place on
    for (std::uint32_t i = 0; ranked && i < officers::kRankPlaces; ++i)
        if (i % 10 && i % 10 <= kMen) st8(0x464A98 + i, 47), officers::set_rank_record(i, kRecord + i % 10 - 1);
}

// The large painting of the select screen. The game unpacks one (0x154E00: a0 which of its places, a1 the number) into squares of 16 x 16 dots and shows it from the
// next picture on. There is none of theirs in its archive: it unpacks the one with nobody on it (44), and he is put into that when it is done
std::uint32_t g_painted[2] = {kNobody, kNobody}, g_faces[2] = {};  // one of ours; or a created officer, whose own portrait is laid there three times as large (the game has a black outline for all of them)
bool paintings_at(std::uint32_t at) { return ld16(at + 0x18) == kPaintWide && ld16(at + 0x1A) == kPaintHigh && ld32(at + 0x1C) == kEmptyPainting + 1; }  // other screens unpack their moving backgrounds here
std::uint32_t large_wanted(Cpu &c) {  // 0x154E00
    const std::uint32_t place = c.r[4].w[0], k = which(c.r[5].w[0], kBody);
    if (place > 1) return 0;
    g_painted[place] = kNobody, g_faces[place] = 0;
    if (!paintings_at(kPaintings + place * kPaintingPlace)) return 0;
    g_painted[place] = k;
    const std::uint32_t face = looks::face_asked();
    g_faces[place] = k == kNobody && c.r[5].w[0] != kEmptyPainting && face && officers::large_face(face) ? face : 0;
    if (k != kNobody || g_faces[place]) set(c.r[5], kEmptyPainting);
    return 0;
}
std::uint32_t large_done(Cpu &) {  // 0x1550D8: whatever is unpacked has been noted (1)
    for (std::uint32_t place = 0; place < 2; ++place) {
        const std::uint32_t at = kPaintings + place * kPaintingPlace;
        if (g_faces[place] && ld32(at + 0x10) == 1) {
            const std::vector<std::array<std::uint8_t, 4>> *him = officers::large_face(std::exchange(g_faces[place], 0));
            if (!him || !paintings_at(at)) continue;
            const std::uint32_t to = ld32(at + 0x28 + ld32(at + 0x30) * 4);
            for (std::uint32_t y = 0; y < 240; ++y)
                for (std::uint32_t x = 0; x < 192; ++x) {
                    const std::array<std::uint8_t, 4> &from = (*him)[y * 192 + x];
                    const std::uint32_t px = x + (kPaintWide - 192) / 2, py = y + 44, dot = to + ((py / 16 * (kPaintWide / 16) + px / 16) * 256 + py % 16 * 16 + px % 16) * 4;
                    for (std::uint32_t i = 0; from[3] && i < 3; ++i) st8(dot + i, static_cast<std::uint8_t>((from[i] * from[3] + ld8(dot + i) * (128u - from[3])) / 128u));
                }
            continue;
        }
        if (g_painted[place] == kNobody || ld32(at + 0x10) != 1) continue;
        const std::uint32_t k = std::exchange(g_painted[place], kNobody);
        if (!on() || !paintings_at(at)) continue;
        const std::uint8_t *him = man(k).portrait.data() + 2 * (0x400 + 64 * 80);
        const std::uint32_t to = ld32(at + 0x28 + ld32(at + 0x30) * 4);
        for (std::uint32_t y = 0; y < kPaintHigh; ++y)
            for (std::uint32_t x = 0; x < kPaintWide; ++x, him += 4) {
                if (!him[3]) continue;
                const std::uint32_t dot = to + ((y / 16 * (kPaintWide / 16) + x / 16) * 256 + y % 16 * 16 + x % 16) * 4;
                for (std::uint32_t i = 0; i < 3; ++i) st8(dot + i, static_cast<std::uint8_t>(std::min(255u, him[i] + ld8(dot + i) * (255u - him[3]) / 255u)));
            }
    }
    return 0;
}

// ---------------------------------------------------------------- Zuo Ci's cards

std::uint32_t g_card = 0;  // the cards he has in his hands
void tests(Cpu &c);

std::uint32_t g_model = 0;  // the record of the body this person is drawn with
std::uint32_t g_drawn = 0, g_corded = ~0u, g_cord = 0;  // whose weapon is being drawn; who of them has a cord, and in which of our two places the weapon is
// 0x1DE1C0: the weapon of a0 is to be drawn, if he shows one
std::uint32_t weapon_of_whom(Cpu &c) {
    g_drawn = c.r[4].w[0] & 0xFFFF, g_corded = ~0u;
    g_model = 0;  // called from two places
    for (std::uint32_t i = 0; i < 2; ++i)
        if (c.r[31].w[0] == game().weapon_back[i]) g_model = c.r[static_cast<std::size_t>(game().weapon_model[i])].w[0];
    return 0;
}

// One more weapon on somebody whose weapon is about to be drawn: this is what the game does for the one in the hand
void hold(Cpu &c, std::uint32_t block, std::uint32_t bone) {
    picture_goes(c, block);
    const std::uint32_t list = (here().packet + ld32(0x70003FF0) * 0x20) & 0x0FFFFFFF;
    Guest g(c);
    const std::uint32_t pair = g.scratch;
    const auto call = [&](std::uint32_t f, std::uint32_t a = 0, std::uint32_t b = 0, std::uint32_t d = 0, std::uint32_t e = 0) {
        g.arg(0, list), g.arg(1, a), g.arg(2, b), g.arg(3, d), g.arg(4, e), g.arg(5, 0), g.call(f);
    };
    const auto two = [&](std::uint64_t one, std::uint64_t other) { st64(pair, one), st64(pair + 8, other), call(0x103160, pair, 1); };
    call(0x102D68), call(0x103030, 2, 3), call(0x102F90);
    two(0x1000000000008001ull, 6), two(ld64(block), 0);
    call(0x102FE8), call(0x103030, 2, 0), call(0x1030B0, 0x11000000), call(0x102EB0, 0xF, 0x6C, 4, 4);
    call(0x103108, 0), call(0x103108, ld32(block + 4) & 0x7FFE0), call(0x103108, bone * 4), call(0x103108, 0);
    call(0x102F40), call(0x102D10);
    const std::uint32_t parts = ld32(block + kParts);
    for (std::uint32_t n = 0; n < ld8(block + 0x70); ++n)
        if (ld32(parts + n * 16 + 4)) call(0x102DC0, ld32(parts + n * 16 + 8), ld32(parts + n * 16 + 4));
}
void hold_begins(Cpu &c) {
    const std::uint32_t list = (here().packet + ld32(0x70003FF0) * 0x20) & 0x0FFFFFFF;
    Guest g(c);
    const auto call = [&](std::uint32_t f, std::uint32_t a = 0, std::uint32_t b = 0) { g.arg(0, list), g.arg(1, a), g.arg(2, b), g.arg(3, 0), g.arg(4, 0), g.arg(5, 0), g.call(f); };
    call(0x102D68), call(0x103030, 2, 0), call(0x1030B0, 0x11000000), call(0x102D10);
}

// Okuni's umbrella and Hideyoshi's staff have joints of their own and motions for them. As Samurai Warriors has it (0x23DC20, 0x23CB78): the joints hang on the hand, and the
// weapon's motion is always at the same picture as the body's. The game's own routines move them, in our memory; the program on the card gets their matrices in the place
// of the body's (as 0x1DE750 sends those: what stands before them, the matrices, start 0, which makes them ready for the view), and the body's back afterwards. The memory of a player: a word (whether the joints are there), then the joints as the game has those of a body, then two times
// (for the two pictures it works on) the matrices of the weapon and of the body, each behind what comes before them in the body's
void jointed(Cpu &c, std::uint32_t at, std::uint32_t block, const Head &h) {
    static struct {
        std::uint32_t move;
        float picture;
        std::uint64_t frame;
        std::uint32_t blends;
    } was[2 + kMostLeads]{};
    const std::uint32_t file = ld32(at + kJoints), n = ld32(file), motions = ld32(file + 4), person = character(g_drawn), drawn = drawing_records() + ld8(person + 0x196) * kDrawnSize, now = ld32(0x70003FF0) & 1;
    const std::uint32_t joints = joints_of(at), body = ld32(drawn + 0x10), matrices = joints + kMostJoints * kBone, size = kBefore + 0x10 + kMostJoints * 64, move = std::min<std::uint32_t>(ld16(person + 0x40), 255);
    static_assert(0x10 + kMostJoints * kBone + 4 * (kBefore + 0x10 + kMostJoints * 64) <= kJointedRoom);
    if (!n || n > kMostJoints || !motions || !body || !g_model || ld16(g_model + 0x398) != g_drawn) return;
    auto &w = was[joint_room(at)];
    const bool fresh = !ld32(joints - 0x10);
    if (fresh) {
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint32_t from = file + ld32(file + 8) + i * 28, to = joints + i * kBone, parent = ld32(from);
            for (std::uint32_t k = 0; k < kBone; k += 4) st32(to + k, 0);
            for (std::uint32_t k = 0; k < 6; ++k) st32(to + k / 3 * 16 + k % 3 * 4, ld32(from + 4 + k * 4));
            for (std::uint32_t k = 0; k < 16; k += 5) put_f(to + 0x40 + k * 4, 1.f);
            st32(to + 0x88, parent < n ? joints + parent * kBone : 0);
            for (std::uint32_t k = 0; k < 2; ++k) st32(to + 0x80 + k * 4, matrices + k * 2 * size + kBefore + 0x10 + i * 64);
        }
        st32(joints - 0x10, 1);
        w = {};
    }
    st32(joints + 0x88, body + ld32(file + 12) * kBone);
    const float picture = f32(person + 0x44);
    const bool moved = fresh || w.move != move || w.picture != picture;
    if (moved) {
        const std::uint32_t which = h.joint[move] < motions ? h.joint[move] : 0, motion = file + ld32(file + 16 + which * 4);
        const float length = static_cast<float>(ld32(motion + 4));
        Guest g(c);
        g.argf(0, length <= picture + 0.0001f ? length - 1 : picture), g.argf(1, 1.f);
        g.arg(0, 0), g.arg(1, n), g.arg(2, w.blends), g.arg(3, joints), g.arg(4, motion);
        w.blends = g.call(game().motion_put) & 0xFF;
        w.move = move, w.picture = picture;
    }
    if (moved || w.frame != frame_count()) {
        w.frame = frame_count();
        Guest g(c);
        for (std::uint32_t i = 0; i < n; ++i) {  // round x, then y, then z, then to its place (sw1/rotorder.py): the game has a program of the other processor for this, which is not there now
            const std::uint32_t to = joints + i * kBone, m = to + 0x40;
            const float sx = std::sin(f32(to)), cx = std::cos(f32(to)), sy = std::sin(f32(to + 4)), cy = std::cos(f32(to + 4)), sz = std::sin(f32(to + 8)), cz = std::cos(f32(to + 8));
            const float rows[3][3] = {{cy, 0, -sy}, {sx * sy, cx, sx * cy}, {cx * sy, -sx, cx * cy}};
            for (std::uint32_t k = 0; k < 3; ++k) put_f(m + k * 16, rows[k][0] * cz - rows[k][1] * sz), put_f(m + k * 16 + 4, rows[k][0] * sz + rows[k][1] * cz), put_f(m + k * 16 + 8, rows[k][2]), st32(m + k * 16 + 12, 0), put_f(m + 48 + k * 4, f32(to + 16 + k * 4));
            put_f(m + 60, 1.f);
            st8(to + 0x8C, 0);
        }
        for (std::uint32_t i = 0; i < n; ++i) g.arg(0, joints + i * kBone), g.call(game().joint_ready);
        copy(matrices + (now * 2 + 1) * size + kBefore + 0x10, ld32(drawn + 8 + now * 4) + 0x10, n * 64);
    }
    static const bool say = std::getenv("DW4_JOINTS") != nullptr;
    if (say) {
        const auto place = [&](std::uint32_t bone) { return ld32(bone + 0x80 + now * 4) + 0x30; };
        const std::uint32_t hand = place(ld32(joints + 0x88)), first = place(joints), last = place(joints + (n - 1) * kBone);
        std::fprintf(stderr, "[joints] %llu: move %u at %.1f, motion %u; hand %.0f %.0f %.0f, first %.0f %.0f %.0f, last %.0f %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), move, picture, h.joint[move],
                     f32(hand), f32(hand + 4), f32(hand + 8), f32(first), f32(first + 4), f32(first + 8), f32(last), f32(last + 4), f32(last + 8));
    }
    const auto send = [&](std::uint32_t which) {
        const std::uint32_t list = (here().packet + now * 0x20) & 0x0FFFFFFF, at = matrices + (now * 2 + which) * size;
        copy(at, ld32(g_model + now * 4), kBefore);
        st32(at + 0xE8, n), st64(at + kBefore, 0), st64(at + kBefore + 8, (0x6C000010ull | n * 4 << 16) << 32);
        Guest g(c);
        const auto call = [&](std::uint32_t f, std::uint32_t a = 0, std::uint32_t b = 0) { g.arg(0, list), g.arg(1, a), g.arg(2, b), g.arg(3, 0), g.arg(4, 0), g.arg(5, 0), g.call(f); };
        call(0x102DC0, at, kBefore / 16 + 1 + n * 4), call(0x102D68), call(0x103030, 2, 0), call(0x1030B0, 0x14000000), call(0x102D10);
    };
    hold_begins(c), send(0), hold(c, block, 0), hold_begins(c), send(1);
}

// Samurai Warriors changes what is in the hands with the move (build_sw1.py, `hands`). s1 the right, s0 the left one, as the game has chosen: only if these are his own
void change_hands(Cpu &c) {
    const std::uint32_t right = c.r[17].w[0], left = c.r[16].w[0], person = character(g_drawn);
    for (std::uint32_t place = 0; place < places() && on(); ++place) {
        const std::uint32_t at = weapon_at(place);
        const std::uint32_t k = ld32(at + kWhose) - 1;
        if ((!right && !left) || (right && right != at) || (left && left != at + kBlock) || k < kOfDw5 || k >= kMen) continue;
        const Head &h = man(k).head;
        const std::uint8_t(&how)[4] = h.hands[std::min<std::uint32_t>(ld16(person + 0x40), 255)];
        const float picture = f32(person + 0x44);
        static const bool say = std::getenv("DW4_HANDS") != nullptr;  // for tests: what is in his hands, move by move
        static std::uint32_t said = 0;
        if (const std::uint32_t is = ld16(person + 0x40) | k << 16; say && is != said) said = is, std::fprintf(stderr, "[hands] %llu: %s, move %u, motion %u, hands %u %u %u %u\n", static_cast<unsigned long long>(frame_count()), h.name, ld16(person + 0x40), ld16(person + 0x42), how[0], how[1], how[2], how[3]);
        const auto &state = h.hold[how[0] ? 1 : picture >= how[1] && picture <= how[2] ? 2 : 0];
        std::uint32_t hand[2] = {0, 0};
        for (const auto &[which, bone] : state) {
            const std::uint32_t block = which ? at + (which == 3 ? kThird : (which - 1) * kBlock) : 0;
            if (!block || !ld32(block + kPointer)) continue;
            if (h.joints[ld32(at + kWhich) & 3] && ld32(at + kJoints)) jointed(c, at, block, h);
            else if ((bone == 32 || bone == 33) && !hand[bone - 32]) hand[bone - 32] = block;
            else hold_begins(c), hold(c, block, bone);
        }
        if (!(how[3] & 1) && ld32(at + kBack + kPointer)) hold_begins(c), hold(c, at + kBack, 34);  // the bone 11 of theirs
        if (h.cord && how[3] & 6) g_corded = g_drawn, g_cord = place;
        set(c.r[17], hand[0]), set(c.r[16], hand[1]);
        if (hand[0] || hand[1]) picture_goes(c, hand[0] ? hand[0] : hand[1]);
        return;
    }
}

// 0x1DE410: the weapon of somebody is about to be drawn, s1 the model in the right hand. It goes to the bone 0x80 / 4; the other four of his cards are the same model on
// the bones 63 to 66, each of which has a movement of its own in all his motions
std::uint32_t weapon_drawn(Cpu &c) {
    const std::uint32_t card = c.r[17].w[0], k = whose(card);
    if (k == kNobody || k >= kOfDw5) change_hands(c);
    if (k == kNobody) return 0;
    tests(c);
    if (man(k).head.cord == 1) g_corded = g_drawn, g_cord = place_at(card);
    if (!man(k).head.cards) return 0;
    g_card = card;
    constexpr std::uint32_t kFirstBone = 63;
    hold_begins(c);
    for (std::uint32_t i = 0; i < man(k).head.cards; ++i) hold(c, card, kFirstBone + i);
    return 0;
}

// A weapon that flies by itself has to tell the card's program its place (start 8 in the first packet, as the bomb has it); one in a hand has that from the
// body before it (start 0xA everywhere, as all weapons have it). So the flying ones are a copy in our memory with the other start.
std::uint32_t flying_card() {
    const std::uint32_t parts = ld32(g_card + kParts), n = ld8(g_card + 0x70);
    if (n > 7) return 0;
    for (std::uint32_t i = 0; i < 0x80; i += 4) st32(kFlying + i, ld32(g_card + i));
    st32(kFlying + kParts, kFlying + 0x80);
    std::uint32_t to = kFlying + 0x100;
    for (std::uint32_t k = 0; k < n; ++k) {
        const std::uint32_t from = ld32(parts + k * 16 + 8), size = ld32(parts + k * 16 + 4) * 16;
        if (to + size > kFlyingEnd) return 0;
        for (std::uint32_t i = 0; i < 16; i += 4) st32(kFlying + 0x80 + k * 16 + i, ld32(parts + k * 16 + i));
        st32(kFlying + 0x80 + k * 16 + 8, to);
        for (std::uint32_t i = 0; i < size; i += 4) st32(to + i, ld32(from + i));
        const std::uint32_t start = to + 4 + (ld32(to) >> 16 & 0xFF) * 16;
        if (k == 0 && start < to + size && ld32(start) == 0x1400000A) st32(start, 0x14000008);
        to += size;
    }
    return kFlying;
}

// A weapon anywhere: 0x1DF7D0 is how the game draws one that lies or flies by itself (0x1C96D0 before it)
void draw_alone(Cpu &c, std::uint32_t block, const float (&m)[16]) {
    const std::uint32_t list = (here().packet + ld32(0x70003FF0) * 0x20) & 0x0FFFFFFF;
    Guest g(c);
    const auto call = [&](std::uint32_t f, std::uint32_t a = 0, std::uint32_t b = 0, std::uint32_t d = 0) { g.arg(0, list), g.arg(1, a), g.arg(2, b), g.arg(3, d), g.arg(4, d), g.call(f); };
    call(0x102D68), call(0x103030, 2, 0), call(0x1030B0, 0x11000000), call(0x103030, 2, 0), call(0x102EB0, 7, 0x6C, 4);
    call(0x103120, game().mix, 0x10), call(0x103120, game().light, 0x10), call(0x102F40), call(0x102D10);
    for (std::uint32_t i = 0; i < 16; ++i) put_f(g.scratch + i * 4, m[i]);
    g.arg(0, block), g.arg(1, g.scratch), g.arg(2, 0x80), g.call(game().drawn_alone);
}
void draw_card(Cpu &c, const float (&place)[3], float turn, float tilt) {
    const float s = std::sin(turn), k = std::cos(turn), u = std::sin(tilt), v = std::cos(tilt);
    draw_alone(c, kFlying, {k, 0, -s, 0, s * u, v, k * u, 0, s * v, -u, k * v, 0, place[0], place[1], place[2], 1});
}
// A piece of a cord as Samurai Warriors has it (0x2D3440): one long, round, of one colour. The bytes it takes
std::uint32_t tube(std::uint32_t to, const float (&how)[5]) {
    constexpr std::uint32_t kSides = 16, kCorners = 2 * (kSides + 1), kSize = (68 + kCorners * 48 + 4 + 15) & ~15u;
    static_assert(0x90 + kSize <= kCordRoom);
    const std::uint32_t head[17] = {0x6C008000 | (4 + 3 * kCorners) << 16, 2, 0x10000000, 0xE, 0, 5, 0, 8, 0, 0x01300000, 0x20000000, 0x16, 0, 0x8000 | kCorners, 0x303E4000, 0x412, 0};
    for (std::uint32_t i = 0; i < 17; ++i) st32(to + i * 4, head[i]);
    for (std::uint32_t i = 0; i < kCorners; ++i) {
        const float round = static_cast<float>(i / 2) * 6.2831853f / kSides, y = std::cos(round), z = std::sin(round);
        const float corner[12] = {how[3], how[4], 0, 0, 0, y, z, 0, static_cast<float>(i % 2), y * how[2], z * how[2], 1};
        for (std::uint32_t n = 0; n < 12; ++n) put_f(to + 68 + (n < 4 ? i * 16 : kCorners * 16 + i * 32 - 16) + n * 4, corner[n]);
    }
    for (std::uint32_t i = 68 + kCorners * 48; i < kSize; i += 4) st32(to + i, 0);
    st32(to + 68 + kCorners * 48, 0x14000008);
    return kSize;
}
// A piece of a cord, one long along x, from here to there
void draw_piece(Cpu &c, std::uint32_t block, const std::array<float, 3> &from, const std::array<float, 3> &to) {
    const float x = to[0] - from[0], y = to[1] - from[1], z = to[2] - from[2], flat = std::hypot(x, z), all = std::hypot(flat, y);
    if (all < 0.01f) return;
    const float sx = flat > 0.001f ? -z / flat : 1, sz = flat > 0.001f ? x / flat : 0;  // level, across it; and across both
    draw_alone(c, block, {x, y, z, 0, sx, 0, sz, 0, y * sz / all, (z * sx - x * sz) / all, -y * sx / all, 0, from[0], from[1], from[2], 1});
}

// 0x1DE728: his weapon has been drawn. The cord between the two sticks of Ling Tong's, as DW5 has it (0x236BE0): from the end of the one to the end of the other, 64 pieces (8
// here) of a curve that hangs through the more the nearer they are to each other
std::uint32_t weapon_was_drawn(Cpu &c) {
    if (g_corded == ~0u) return 0;
    const std::uint32_t at = weapon_at(g_cord), k = whose(at), ours = (empires() ? kCordsHere + g_cord * kCordRoom : g_cord < 2 ? kCords + g_cord * kCordRoom : kLeadCords + (g_cord - 2) * kCordRoom), bones = ld32(drawing_records() + ld8(character(g_corded) + 0x196) * kDrawnSize + 0x10);
    g_corded = ~0u;
    if (k == kNobody || !bones) return 0;
    const std::uint32_t which = ld32(at + kWhich) & 3;
    const Head &h = man(k).head;
    const std::uint32_t size = h.cord > 1 ? tube(ours + 0x90, h.ends[which]) : sizeof(Head::cords[0]);
    picture_goes(c, at);
    copy(ours, at, 0x80), st8(ours + 0x70, 1), st32(ours + kParts, ours + 0x80);
    st32(ours + 0x80, 0), st32(ours + 0x84, size / 16), st32(ours + 0x88, ours + 0x90), st32(ours + 0x8C, 0);
    if (h.cord == 1) put(ours + 0x90, h.cords[which], size);
    std::uint32_t model = at;  // the one in the right hand, or, where there is none, the left one
    if (!ld32(model + kParts)) model += kBlock;
    st32(ours + 0x90 + 40, ld32(ld32(ld32(model + kParts) + 8) + 40));  // where his weapon's colours are: the game has put that into the first packet of the stick
    std::array<float, 3> end[2];
    if (h.cord > 1) {  // straight, and Hanzo's by way of his hand: the right one (bone 18) or the left (19), as the move says
        const auto point = [&](std::uint32_t bone, float ahead) {
            const std::uint32_t m = ld32(bones + bone * 0x90 + 0x80 + ld32(0x70003FF0) * 4);
            std::array<float, 3> p{};
            for (std::uint32_t n = 0; m && n < 3; ++n) p[n] = ahead * f32(m + n * 4) + f32(m + 0x30 + n * 4);
            return p;
        };
        if (h.cord == 4) {  // from the end of each of the three pieces of the staff to the next one
            const std::uint32_t joints = joints_of(at);
            const auto joint = [&](std::uint32_t i, float ahead) {
                const std::uint32_t m = ld32(joints + i * kBone + 0x80 + (ld32(0x70003FF0) & 1) * 4);
                std::array<float, 3> p{};
                for (std::uint32_t n = 0; m && n < 3; ++n) p[n] = ahead * f32(m + n * 4) + f32(m + 0x30 + n * 4);
                return p;
            };
            for (std::uint32_t i = 1; i < 3; ++i) draw_piece(c, ours, joint(i, h.ends[which][0]), joint(i + 1, h.ends[which][1]));
            return 0;
        }
        const auto one = point(32, h.ends[which][0]), other = point(33, h.ends[which][1]);
        if (h.cord == 2) return draw_piece(c, ours, one, other), 0;
        const auto hand = point(h.hands[std::min<std::uint32_t>(ld16(character(g_drawn) + 0x40), 255)][3] & 4 ? 18 : 19, 0);
        return draw_piece(c, ours, hand, one), draw_piece(c, ours, hand, other), 0;
    }
    for (std::uint32_t i = 0; i < 2; ++i) {
        const std::uint32_t m = ld32(bones + (33 - i) * 0x90 + 0x80 + ld32(0x70003FF0) * 4);
        if (!m) return 0;
        for (std::uint32_t n = 0; n < 3; ++n) end[i][n] = h.boxes[1][which][0] * f32(m + n * 4) + f32(m + 0x30 + n * 4);
    }
    static const bool log_cord = std::getenv("DW4_CORD") != nullptr;
    if (log_cord) std::fprintf(stderr, "[cord] %llu: %.0f %.0f %.0f to %.0f %.0f %.0f\n", frame_count(), end[0][0], end[0][1], end[0][2], end[1][0], end[1][1], end[1][2]);
    const float hangs = std::max(0.f, 3 * (20 - std::hypot(end[1][0] - end[0][0], end[1][1] - end[0][1], end[1][2] - end[0][2])));
    constexpr std::uint32_t kPieces = 8;
    std::array<float, 3> was = end[0];
    for (std::uint32_t i = 1; i <= kPieces; ++i) {
        const float t = static_cast<float>(i) / kPieces, one = t - 2 * t * t + t * t * t, two = t * t * t - t * t, over = 3 * t * t - 2 * t * t * t;
        std::array<float, 3> is;
        for (std::uint32_t n = 0; n < 3; ++n) is[n] = ((1 - over + one) * end[0][n] + (over + two) * end[1][n] + (n == 1 ? (one - two) * hangs : 0.f)) / (1 + one + two);
        draw_piece(c, ours, was, is);
        was = is;
    }
    return 0;
}

// What he throws in his charges 5 and 6 are cards. As DW5 has it (0x299CA0, 0x299ED0): first a ring of them 220 before him, 180 to 230 wide, 7 narrower with every
// picture and turning by 0.12; then (0x29A260, 0x29A3C0) two times four, 20 to 50 off the middle, turning by up to 0.16
void cards_fly(Cpu &c, std::uint32_t it, bool gather) {
    if (const std::uint32_t k = whose(g_card); k == kNobody || !man(k).head.cards || !flying_card()) return;
    const float age = ld16(it + 0x50), yaw = f32(it + 4), dx = std::sin(yaw), dz = std::cos(yaw);
    const std::uint32_t slot = (it - ld32(game().things)) / 0xA0;
    for (std::uint32_t i = 0; i < (gather ? 5u : 8u); ++i) {
        const auto any = [&](std::uint32_t k) { return static_cast<float>((slot * 7919 + i * 104729 + k * 15485863 + 12345) * 2654435761u >> 16) / 65536.f; };  // the same in every picture of a throw
        const float wide = gather ? 180 + any(1) * 50 - 7 * age : 20 + any(1) * 30, round = any(2) * 6.2831853f + age * (gather ? 0.12f : 0.01f + any(3) * 0.15f), ahead = gather ? 220.f : age * (0.75f + any(4) * 5);
        const float side = std::cos(round) * wide, up = std::sin(round) * wide;
        draw_card(c, {f32(it + 0x20) + dx * ahead + dz * side, f32(it + 0x24) - (gather ? 20.f : 50.f) - up, f32(it + 0x28) + dz * ahead - dx * side}, yaw + any(5) * 6.28f + age * 0.3f, any(6) * 6.28f + age * 0.4f);
    }
}

// 0x1E39F0: one of the things thrown is drawn (s1), by its number (+5A); theirs look like others. And what comes after it in his hand (flag 0x1000 of DW5) begins in its
// last picture
std::uint32_t thrown_drawn(Cpu &c) {
    const std::uint32_t it = c.r[17].w[0], what = ld8(it + 0x5A), k = thrower(what);
    if (k == kNobody) return 0;
    const std::uint32_t mark = kStarted + (it - ld32(game().things)) / 0xA0, row = kAllThrown + what * kThrownSize, who = ld32(it + 0x4C);
    if (ld16(it + 0x50) + 1u < ld16(it + 0x52)) st8(mark, 0);
    else if (ld32(row + 0x20) & 0x1000 && !ld8(mark) && who != 0xFF && ld16(character(who) + 0x40) >= 150)
        st8(mark, 1), begin(c, who, ld8(row + 0x2B), man(k).thrown_from(ld16(character(who) + 0x40))[2], ld32(kAllThrown + ld8(row + 0x2B) * kThrownSize + 0x20) & 0x800);
    std::uint32_t place = 0, which_ = 0;
    const bool others = k >= kOfDw5 && thrown_of(what, place, which_);
    std::uint8_t look = man(k).head.looks[others ? which_ : (what - kFirstThrown) % kMostThrown];
    if (look < 0xFD && others && swfx::draws(k - kOfDw5, which_)) look = 0xFC;  // nothing of the game's own
    if (look >= 0xFD) cards_fly(c, it, look == 0xFD);
    set(c.r[2], look);
    return game().look_on;
}

// 0x1DCE60: what somebody who is drawn (a0) has about him during an attack. While he gathers strength for a charge (bit 0 of the attack's flags, up to its byte C) the game hangs a white
// flash on the hand that strikes (0x1A3E30); Samurai Warriors has a smoke on both
bool g_smoke = false;
std::uint32_t charge_drawn(Cpu &c) {
    g_smoke = false;
    const std::uint32_t body = c.r[4].w[0], who = ld32(body + 0x28);
    if (!on() || who >= 0xFF) return 0;
    const std::uint32_t man_ = character(who), k = armed_as(man_);
    if (k == kNobody || k < kOfDw5) return 0;
    const std::uint32_t row = ld32(man_ + 0x60), pressed = ld32(man_ + 0x220), at_ = ld32(body + 0x34);
    const float now = f32(man_ + 0x44);
    Swing *his = std::find_if(std::begin(g_swings), std::end(g_swings), [&](const Swing &s) { return s.at == at_ || !s.at; });
    if (his == std::end(g_swings)) his = g_swings;  // (everybody here has one; more cannot be)
    Swing &swing_ = *his;
    if (swing_.at != at_) swing_ = {at_, 1};
    if (ld16(man_ + 0x40) >= 150) {
        const std::uint32_t is = ld32(row + 4);
        swing_.sort = is & 0x40000C || ld32(man_ + 0x1A0) & 0x70 ? 2 : is & 1 ? 0 : 1;
        if (const std::uint32_t ring = man(k).head.hands[std::min<std::uint32_t>(ld16(man_ + 0x40), 255)][3] >> 4; ring && pressed & 2) {
            const float place[3] = {f32(man_), f32(man_ + 4), f32(man_ + 8)};
            swfx::ring(c, k - kOfDw5, place, ring);
        }
    }
    static const bool tell = std::getenv("DW4_SWFX_LOG") != nullptr;
    static std::uint32_t before = 0;
    if (tell && pressed != before) std::fprintf(stderr, "[swfx] %llu: buttons %X, move %u, flags %X\n", static_cast<unsigned long long>(frame_count()), before = pressed, ld16(man_ + 0x40), ld32(row + 4));
    if (ld16(man_ + 0x40) < 150 || !(ld32(row + 4) & 1) || !(now >= 0.0f && now < static_cast<float>(ld8(row + 0xC)))) return swfx::hands(c, who, nullptr, nullptr), 0;
    const std::uint32_t half = ld32(0x70003FF0) & 1, page = ld8(body + 0x2C + (half ^ 1)) ? half ^ 1 : half;
    float at[2][3];
    for (std::uint32_t side = 0; side < 2; ++side)
        for (std::uint32_t i = 0; i < 3; ++i) at[side][i] = f32(ld32(ld32(body + 0x10) + (19 - side) * kBone + page * 4 + 0x80) + 0x30 + 4 * i);
    g_smoke = swfx::hands(c, who, at[0], at[1]);
    return 0;
}
// 0x1D62F0: the ribbon behind a weapon is ready for this view, a1 is its packet
std::uint32_t ribbon_drawn(Cpu &c) {
    const std::uint32_t packet = c.r[5].w[0];
    if (on())
        for (const Swing &s : g_swings)
            if (s.at && packet >= s.at && packet < s.at + 2 * 0x1C30 && taken() && swfx::ribbon(packet, s.sort)) return game().ribbon_on;
    return 0;
}
std::uint32_t charge_flash(Cpu &c) { return g_smoke ? c.r[31].w[0] | kReturn : 0; }

// 0x25F2E0: what glows around somebody who calls out (the button for it is R3): a2 is their set of moves. The game keeps a routine for each set (0x31D420), for 54 sets; ours are the
// 66th and 67th, and up to 1.27 the game jumped to address 0 there: every guest ended the game with it. They get the ordinary one, which 34 of the 54 have, the first too.
std::uint32_t called_out(Cpu &c) {
    if ((c.r[6].w[0] & 0xFFFF) >= 54) c.r[6].d[0] = 0;
    return 0;
}

// 0x1BD570: which element a blow has and how strong: a0 who hits (FF nobody), a1 the row, a2 and a3 where the two go. With bit 0 in its flags the game takes the orb of the
// player, and only when his Musou is full; an element of its own is for rows without that bit. Things of DW5 have both (the fire of Zuo Ci's jump charge), so theirs are answered here.
// What flies has a copy of its row, so they are known by the 40 in the number; the game's own go from 0 to 6.
std::uint32_t element(Cpu &c) {
    const std::uint32_t row = c.r[5].w[0], flags = ld32(row + 4), own = ld8(row + 0x1B);
    if (!on() || c.r[4].w[0] == 0xFF || (flags & 0x80020000) != 0x80020000 || !(own & 0x40)) return 0;
    const std::uint32_t move = ld16(character(c.r[4].w[0]) + 0x40), is = own & 0x80 && move >= 182 && move < 190 ? 2 : own & 7;  // two together: lightning
    st32(c.r[6].w[0], is), st32(c.r[7].w[0], 1);
    static const bool log = std::getenv("DW4_DW5_LOG") != nullptr;
    static unsigned told[8];
    if (log && told[is]++ < 6) std::fprintf(stderr, "[dw5] a thing of %u with element %u, in move %u\n", c.r[4].w[0], is, move);
    return c.r[31].w[0] | kReturn;
}

// 0x1D79B0: what is drawn of somebody (a0) has just got the turns of its joints from the motion. The fingers are ten times two joints (20 to 31, 35 to 42), and most motions of
// Samurai Warriors say nothing about some or all of them: there they rest as a table says (0x23CB28), here they would keep what the motion before has left. Eight get the turn
// of another one (28 to 31 each for two), if the motion names that one. And the thumbs (20, 21) sit 80 degrees further round on their hands than on XL's: in the motions
// everybody shares (bit 1 of the row's last byte) they are turned back, build_sw1.py does it for the ones in their own files
std::uint32_t fingers_rest(Cpu &c) {
    const std::uint32_t body = c.r[4].w[0], person = ld32(body + 0x28), joints = ld32(body + 0x10), his = on() && person != 0xFF ? ld8(character(person) + 0x192) : 0u, k = swlead::is(his) && present(kOfDw5) ? kOfDw5 : which(his, kBody);  // (the other officers of that game have the same hands as its 19)
    static const bool was = std::getenv("DW4_OLD_FINGERS") != nullptr;  // to compare
    const std::uint32_t has = on() && person != 0xFF ? armed_as(character(person)) : k;  // whose moves these are
    const bool his_hands = k != kNobody && k >= kOfDw5, his_moves = has != kNobody && has >= kOfDw5;
    if ((!his_hands && !his_moves) || !joints || was) return 0;
    const std::uint32_t row = ld32(character(person) + 0x5C);
    const bool common = !his_moves || (row && ld8(row + 0xF) & 2);  // a motion of this game: one everybody has, or any of them when he carries a weapon of this game
    if (!his_hands && common) return 0;                             // hands of this game in such a motion
    const float (&rest)[20][3] = man(his_moves ? has : k).head.fingers;
    static constexpr std::uint8_t kFrom[8] = {29, 28, 31, 30, 29, 28, 31, 30};  // of 35 to 42: the table at 0x319C00
    const auto moved = [&](std::uint32_t i) { return !ld8(joints + i * kBone + 0x8C); };
    std::array<bool, 43> hang{};
    for (std::uint32_t i = 20; i < 43; ++i) hang[i] = (i < 32 || i >= 35) && !moved(i) && (i < 32 || !moved(kFrom[i - 35]));
    for (std::uint32_t i = 20; i < 43; ++i)
        if (hang[i]) {
            for (std::uint32_t n = 0; n < 3; ++n) put_f(joints + i * kBone + n * 4, rest[i < 32 ? i - 20 : i - 23][n]);
            st8(joints + i * kBone + 0x8C, 0);
        } else if (his_hands && i >= 35 && !moved(i)) {  // XL gives these the turn AND the place of their neighbour next; Samurai Warriors only the turn, their pieces are a little shorter
            copy(joints + i * kBone, joints + kFrom[i - 35] * kBone, 12);
            st8(joints + i * kBone + 0x8C, 0);
        }
    // XL's motion on his hands; or his motion on hands of XL, the same turn the other way
    for (std::uint32_t side = 0; side < 2 && his_hands == common; ++side) {
        const std::uint32_t at = joints + (20 + side) * kBone;
        if (his_hands && (hang[20 + side] || !moved(20 + side))) continue;
        const float s = side ? -1.0f : 1.0f, by[3][3] = {{0.175613f, -0.943182f, 0.282080f * s}, {0.968584f, 0.216787f, 0.121858f * s}, {-0.176084f * s, 0.251818f * s, 0.951620f}};
        const float sx = std::sin(f32(at)), cx = std::cos(f32(at)), sy = std::sin(f32(at + 4)), cy = std::cos(f32(at + 4)), sz = std::sin(f32(at + 8)), cz = std::cos(f32(at + 8));
        const float r[3][3] = {{cy * cz, cy * sz, -sy}, {sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy}, {cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy}};
        const auto m = [&](int i, int j) { return his_hands ? r[i][0] * by[0][j] + r[i][1] * by[1][j] + r[i][2] * by[2][j] : r[i][0] * by[j][0] + r[i][1] * by[j][1] + r[i][2] * by[j][2]; };
        put_f(at, std::atan2(m(1, 2), m(2, 2))), put_f(at + 4, -std::asin(std::clamp(m(0, 2), -1.0f, 1.0f))), put_f(at + 8, std::atan2(m(0, 1), m(0, 0)));
    }
    return 0;
}

// 0x1D7A90: somebody (a1) makes one of the motions everybody has, a0 what is drawn of him; the game puts the weapon of some of them right for it. DW5 gathers the four
// other cards in the hand then (0x171BF0)
std::uint32_t common_motion(Cpu &c) {
    const std::uint32_t k = on() ? armed_as(character(c.r[5].w[0])) : kNobody;  // how his weapon lies in a hand
    if (k == kNobody) return 0;
    for (std::uint32_t half = 0; half < 2; ++half)
        for (std::uint32_t n = 0; man(k).head.common >> half & 1 && n < 6; ++n) put_f(ld32(c.r[4].w[0] + 0x10) + (32 + half) * 0x90 + n / 3 * 16 + n % 3 * 4, man(k).head.put[half][n]);
    for (std::uint32_t bone = 63; bone < 63 + man(k).head.cards; ++bone) {
        const std::uint32_t at = ld32(c.r[4].w[0] + 0x10) + bone * 0x90;
        for (std::uint32_t i = 0; i < 16; i += 4) st32(at + 0x10 + i, 0);
        st8(at + 0x8C, 0);
    }
    return 0;
}

// ---------------------------------------------------------------- for tests

void tests(Cpu &c) {
    static const char *show = std::getenv("DW4_THROW");  // <frame>:<every>:<first>:<last>: one thing after the other from his hand while he stands, to see how each looks
    static unsigned long long shown = 0;
    unsigned long long from = 0;
    unsigned every = 1, first = 0, last = 0;
    if (show && frame_count() != shown && std::sscanf(show, "%llu:%u:%u:%u", &from, &every, &first, &last) == 4 && frame_count() >= from && (frame_count() - from) % every == 0 && first + (frame_count() - from) / every <= last)
        shown = frame_count(), begin(c, 0, first + static_cast<unsigned>((frame_count() - from) / every), 32, false);
    static const char *duel = std::getenv("DW4_DUEL");  // <frame>[:<squad>]: from then on the first enemy (from this squad on) who leads one and may challenge him does
    static bool asked = false;
    for (std::uint32_t squad = duel && std::strchr(duel, ':') ? std::atoi(std::strchr(duel, ':') + 1) : 0; duel && !asked && frame_count() >= std::strtoull(duel, nullptr, 10) && squad < 255; ++squad) {
        if (empires()) break;
        const std::uint32_t row = 0x490CF0 + 0x6798 + squad * 0x68;
        if (ld8(0x4DD45C + squad) != 9 || !(ld8(row + 0x5C) & 1) || !(ld8(0x46C5BC + ld8(row + 0x55) * 0x1A0 + 0x1040) & 2)) continue;
        asked = true;
        std::fprintf(stderr, "[dw5] squad %u challenges him, leader %u, person %u\n", squad, ld8(row + 0x55), ld16(0x46C5BC + ld8(row + 0x55) * 0x1A0 + 0x1000));
        Guest g(c);
        g.arg(0, 0), g.arg(1, squad), g.call(0x19C010);
        break;
    }
}

// The squad of somebody, 0 when he has none
std::uint32_t squad_of(std::uint32_t index) {
    const std::uint32_t member = member_record(ld8_wide(character(index) + 0x1AE));
    return ld8_wide(member + 9) == index && is_squad(ld32(member)) ? ld32(member) : 0;
}

// DW4_DW5_LOG=1: every move of the first player, for comparisons: its number, the motion, and how many pictures the one before took
void every_frame() {
    static const int full = std::getenv("DW4_FULL") ? std::atoi(std::getenv("DW4_FULL")) : 0;  // 1: his Musou is always full; 2: and he has a sixth of his life (the true Musou); 3, 4: the same, but full only until he first uses it
    static const std::uint32_t gauge = std::getenv("DW4_GAUGE") ? static_cast<std::uint32_t>(std::atoi(std::getenv("DW4_GAUGE"))) : 0;  // so much instead of all he has: the two games give them different ones
    if (full && running() != Game::Other && ld32(here().characters)) {
        static int once[2] = {};
        static bool used[2] = {};
        for (std::uint32_t i = 0; i < people(); ++i) {
            const std::uint32_t man = character(i), most = ld16(man + 0x1E2), which = ld32(man + 0x19C) - first_player();
            if (which > 1 || !most) continue;
            if (gauge && most != gauge) st16(man + 0x1E2, static_cast<std::uint16_t>(gauge));  // (a Musou wants a full one)
            used[which] |= full > 2 && ld16(man + 0x40) >= 150 && ld32(ld32(man + 0x60) + 4) & 12;
            if (!used[which] && !swmoves::lasts(which) && ld16(man + 0x40) < 150) st16(man + 0x1E4, static_cast<std::uint16_t>((gauge ? gauge : most) * 16));
            if (full % 2 == 0 && ld16(man + 0x1E0) && once[which]++ < 3) st16(man + 0x1DE, static_cast<std::uint16_t>(ld16(man + 0x1E0) / 6));
        }
    }
    if (static const bool beside = std::getenv("DW4_BESIDE") != nullptr; beside && running() == Game::Xl && ld32(0x3623C0)) {  // the second player stands beside the first, for the Musou of two
        std::uint32_t who[2] = {};
        for (std::uint32_t i = 0; i < people(); ++i)
            if (const std::uint32_t which = ld32(character(i) + 0x19C) - first_player(); which < 2) who[which] = character(i);
        if (who[0] && who[1] && ld16(who[1] + 0x40) < 150)
            for (const std::uint32_t k : {0u, 0x90u}) st32(who[1] + k, std::bit_cast<std::uint32_t>(f32(who[0] + k) + 120)), st32(who[1] + k + 8, ld32(who[0] + k + 8)), st32(who[1] + 0x94, ld32(who[0] + 0x94));
    }
    static const bool trace = std::getenv("DW4_TRACE_MAN") != nullptr;  // where the first player is in his move, in every picture (zuoci/sw1/trace.py writes the same of the original)
    if (trace && running() != Game::Other && ld32(here().characters)) {
        static const std::uint32_t whom = std::getenv("DW4_TRACE_WHO") ? static_cast<std::uint32_t>(std::atoi(std::getenv("DW4_TRACE_WHO"))) : 0;
        const std::uint32_t man = character(whom);
        const auto v = [man](std::uint32_t at) { return static_cast<double>(f32(man + at)); };
        std::fprintf(stderr, "[man] %llu %u %.2f %.0f %.2f %.1f %.1f %.3f %u %X %.2f\n", static_cast<unsigned long long>(frame_count()), ld16(man + 0x40), v(0x44), v(0x48), v(0x4C), v(0x90), v(0x98), v(0x84), ld16(man + 0x1E4), ld32(man + 0x220), v(0x94));
    }
    if (static const char *bones = std::getenv("DW4_BONES"); bones && running() == Game::Xl && ld32(here().characters) && frame_count() == std::strtoull(bones, nullptr, 10)) {  // the joints of the first player at this picture
        const std::uint32_t man = character(0), body = drawing_records() + ld8(man + 0x196) * kDrawnSize, joints = ld32(body + 0x10), n = ld16(body + 0x1E);
        std::fprintf(stderr, "[bones] body %u, %u joints, moves %X, attack %X\n", ld8(man + 0x192), n, ld32(man + 0x5C), ld32(man + 0x60));
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint32_t at = joints + i * kBone, parent = ld32(at + 0x88), m = ld32(at + 0x80);
            std::fprintf(stderr, "[bones] %u under %d: turned %.2f %.2f %.2f, at %.1f %.1f %.1f, said %u, in the world %.0f %.0f %.0f\n", i, parent ? static_cast<int>((parent - joints) / kBone) : -1, static_cast<double>(f32(at)), static_cast<double>(f32(at + 4)), static_cast<double>(f32(at + 8)),
                         static_cast<double>(f32(at + 16)), static_cast<double>(f32(at + 20)), static_cast<double>(f32(at + 24)), ld8(at + 0x8C), m ? static_cast<double>(f32(m + 48)) : 0., m ? static_cast<double>(f32(m + 52)) : 0., m ? static_cast<double>(f32(m + 56)) : 0.);
        }
    }
    static const bool log = std::getenv("DW4_DW5_LOG") != nullptr;
    static std::uint32_t move = ~0u, since = 0, life = 0;
    if (!log || running() == Game::Other || !ld32(here().characters)) return;
    const auto d = [](std::uint32_t at) { return static_cast<double>(f32(at)); };
    const std::uint32_t man = character(0), now = ld16(man + 0x40), row = ld32(man + 0x5C), attack = ld32(man + 0x60);
    static const bool thrown = std::getenv("DW4_THROWN") != nullptr;  // where everything that was thrown is, in every picture
    for (std::uint32_t i = 0, it = ld32(game().things); thrown && it && i < 64; ++i, it += 0xA0)
        if (ld8(it + 0x56))
            std::fprintf(stderr, "[thrown] %llu: %u kind %02x of %u, picture %u of %u, flags %x, at %.0f %.0f %.0f (he %.0f %.0f %.0f) speed %.0f\n", static_cast<unsigned long long>(frame_count()), i, ld8(it + 0x5A), ld32(it + 0x4C), ld16(it + 0x50), ld16(it + 0x52), ld32(it + 0x48),
                         d(it + 0x20), d(it + 0x24), d(it + 0x28), d(man), d(man + 4), d(man + 8), d(it + 0x44));
    std::uint32_t others = 0;
    for (std::uint32_t i = 1; i < people(); ++i) others += static_cast<std::uint32_t>(std::max<int>(static_cast<std::int16_t>(ld16(character(i) + 0x1DE)), 0));
    static bool told = false;  // where the nearest people of the other side are, to go to them (DW4_VISIT)
    if (!told && squad_of(0)) {
        told = true;
        std::vector<std::pair<float, std::uint32_t>> near;
        for (std::uint32_t squad = here().squads; squad < here().squads + kSquadCount * kSquadSize; squad += kSquadSize)
            if (ld32(squad) && ld8(squad + 0x50) && ld8(squad + 0x4E) != ld8(squad_of(0) + 0x4E)) near.push_back({std::hypot(f32(squad + 0x10) - f32(man), f32(squad + 0x14) - f32(man + 8)), squad});
        std::sort(near.begin(), near.end());
        std::fprintf(stderr, "[near] he is at %.0f %.0f %.0f\n", d(man), d(man + 4), d(man + 8));
        for (std::size_t k = 0; k < std::min<std::size_t>(near.size(), 10); ++k)
            std::fprintf(stderr, "[near] squad %u of %u at %.0f %.0f, %.0f away\n", (near[k].second - here().squads) / kSquadSize, ld8(near[k].second + 0x50), d(near[k].second + 0x10), d(near[k].second + 0x14), static_cast<double>(near[k].first));
    }
    ++since;
    if (now == move && others == life) return;
    if (now != move && row > 0x100000 && row < 0x10000000)
        std::fprintf(stderr, "[move] %llu: %u (flags %08x motion %u, next %u.%02x, sound %02x at %u, set %u), the one before took %u%s\n", static_cast<unsigned long long>(frame_count()), now, ld32(row),
                     ld8(row + 14), ld8(row + 8), ld8(row + 9), ld8(row + 10), ld8(row + 12), ld8(row + 15), since, attack ? "" : ", no attack");
    if (now != move) since = 0;
    if (life && others < life) std::fprintf(stderr, "[hits] %llu: %u less life for the others, in move %u at %.0f\n", static_cast<unsigned long long>(frame_count()), life - others, now, d(man + 0x44));
    move = now, life = others;
}

}  // namespace dw4ce::dw5
