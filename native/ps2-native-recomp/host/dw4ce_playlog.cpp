// Dynasty Warriors 4 Complete Edition: the play log. While somebody plays, a text file next to the other logs (saves\logs\play_<date>_<time>.txt) says how
// each battle went: every ten seconds the speed and the size of the crowd, and at once what stands out. A problem report (F9) gets a line here
// and, in its own folder, the last half minute of everybody's movements (crowd.bin; native/tools/crowd.py reads it).
//
// The game's thread only counts and puts lines together; a thread beside it writes them, each at once, so a crash costs no line.
//
// Tests: DW4_PLAY_LOG=<folder> keeps the log without a window too, DW4_PLAY_LOG=0 switches it off.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"

#include "ps2/between.hpp"
#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dw4ce::playlog {

using namespace ps2;

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::uint32_t kNameCount = 352;

constexpr int kEvery = 10;                     // seconds between two lines of a battle
constexpr std::uint64_t kSampleFrames = 10;    // between two pictures of the crowd
constexpr std::size_t kSamples = 180;          // half a minute
constexpr std::size_t kKept = 30;              // logs of earlier sessions
constexpr double kHitch = 50, kStandstill = 1500;  // ms

// ---------------------------------------------------------------- the writing thread
struct Job {
    std::string line;
    double wall_ms = 0;                             // of a line about speed: the time it covers, for the share of each thread
    std::string crowd_file;                         // or: a crowd to write
    std::vector<std::vector<std::uint32_t>> crowd;
};
struct Writer {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Job> jobs;
    std::FILE *file = nullptr;
    std::atomic<bool> idle{true};
};
Writer &writer() {
    static Writer *const w = new Writer;  // never freed: the thread may still wait on it when the program ends
    return *w;
}
std::atomic<bool> g_on{false};

void work() {
    Writer &w = writer();
    std::vector<std::pair<std::uint32_t, double>> before = thread_times();
    for (;;) {
        Job job;
        {
            std::unique_lock lock(w.mutex);
            if (w.jobs.empty()) w.idle = true;
            w.wake.wait(lock, [&] { return !w.jobs.empty(); });
            job = std::move(w.jobs.front());
            w.jobs.pop_front();
        }
        if (!job.crowd_file.empty()) {
            if (std::FILE *f = os::open(job.crowd_file, "wb")) {
                for (const auto &sample : job.crowd) std::fwrite(sample.data(), 4, sample.size(), f);
                std::fclose(f);
            }
            continue;
        }
        if (job.wall_ms > 0) {
            // how busy the busiest threads were: near 100 % is a thread that cannot keep up
            const auto now = thread_times();
            std::vector<double> used;
            for (const auto &[id, ms] : now) {
                double was = 0;
                for (const auto &[old, then] : before)
                    if (old == id) was = then;
                used.push_back(ms - was);
            }
            before = now;
            std::sort(used.rbegin(), used.rend());
            job.line += "; busiest threads";
            for (std::size_t i = 0; i < used.size() && i < 4; ++i) job.line += (i ? ", " : " ") + std::to_string(std::min(100, static_cast<int>(used[i] * 100 / job.wall_ms + 0.5))) + " %";
            const ps2::CoreTale tale = ps2::core_tale();
            if (tale.small[0] >= 0) job.line += "; on small cores: game " + std::to_string(tale.small[0]) + " %, vectors " + std::to_string(std::max(tale.small[1], 0)) + " %, drawing " + std::to_string(std::max(tale.small[2], 0)) + " %";
            if (tale.others >= 0) {
                char rest[64];
                std::snprintf(rest, sizeof rest, "; everything else on this computer: %.1f processors busy", tale.others);
                job.line += rest;
            }
            if (tale.ghz > 0) {
                char speed[48];
                std::snprintf(speed, sizeof speed, "; core speed %.1f GHz, least %.1f", tale.ghz, tale.ghz_least);
                job.line += speed;
            }
        }
        std::fprintf(w.file, "%s\n", job.line.c_str());
        std::fflush(w.file);
    }
}

void post(Job job) {
    Writer &w = writer();
    const std::lock_guard lock(w.mutex);
    if (!w.file) return;
    w.idle = false;
    w.jobs.push_back(std::move(job));
    w.wake.notify_one();
}

std::string clock_text(const char *format) {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char text[40];
    std::strftime(text, sizeof text, format, &local);
    return text;
}

// A line with the time of day and the frame in front, so it can be found in the other logs and in a recording
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void say(double wall_ms, const char *format, ...) {
    char text[700];
    va_list list;
    va_start(list, format);
    std::vsnprintf(text, sizeof text, format, list);
    va_end(list);
    char front[60];
    std::snprintf(front, sizeof front, "%s  f%-7llu ", clock_text("%H:%M:%S").c_str(), static_cast<unsigned long long>(frame_count()));
    Job job;
    job.line = front + std::string(text), job.wall_ms = wall_ms;
    post(std::move(job));
}

// ---------------------------------------------------------------- what the game knows
bool there(std::uint32_t number) { return number != kNobody && ld8_wide(character(number) + 0x1AE) == number; }
float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }

std::string name_of(std::uint32_t number) {
    const std::uint32_t who = ld8(character(number) + 0x192), at = who < kNameCount ? ld32(here().names + who * 4) : 0;
    std::string name;
    if (at >= 0x100000u && at < kRamSize)
        for (std::uint32_t i = 0; i < 24; ++i) {
            const std::uint32_t c = ld8(at + i);
            if (!c) break;
            if (c < 32 || c > 126) return "character " + std::to_string(who);
            name += static_cast<char>(c);
        }
    return name.empty() ? "character " + std::to_string(who) : name;
}

// With FPS UNLOCK: how many pictures there are with those in between
std::string shown_text() {
    const int rate = ps2::between::rate();
    return rate > 0 ? " (" + std::to_string(rate) + " shown)" : std::string();
}

std::string settings_text() {
    const Settings &s = settings();
    if (chosen().original) return "DW4_ORIGINAL is on, resolution " + std::to_string(static_cast<int>(video_scale())) + "x";
    char text[290];
    std::snprintf(text, sizeof text, "view distance %d, troop distance %d, soldiers %d, squad size %s, mass battles %s, CPU power %d, camera height %d, resolution %dx%s", s.level_view, s.troop_view, s.troops,
                  s.squad <= 0 ? "normal" : std::to_string(s.squad).c_str(), s.crowded ? "on" : "off", s.power, s.height, static_cast<int>(video_scale()),
                  s.fps > 0 ? (", FPS unlock " + std::to_string(graphics::kFps[std::min(s.fps, graphics::kFpsSteps)])).c_str() : "");
    return text;
}

// ---------------------------------------------------------------- the crowd of the last half minute
std::deque<std::vector<std::uint32_t>> g_crowd;

struct Walk {
    float x = 0, z = 0, dx = 0, dz = 0;
    std::uint32_t turns = 0;  // one bit per sample: he turned round
    bool known = false;
};
std::array<Walk, kNumbers> g_walk;

void sample_crowd() {
    std::vector<std::uint32_t> sample;
    if (g_crowd.size() >= kSamples) sample = std::move(g_crowd.front()), g_crowd.pop_front();
    if (!crowd::snapshot(sample)) return;
    g_crowd.push_back(std::move(sample));
    // who turns round while he walks
    for (std::uint32_t i = 0; i < people(); ++i) {
        Walk &w = g_walk[i];
        if (!there(i)) {
            w = {};
            continue;
        }
        const float x = ldf(character(i)), z = ldf(character(i) + 8);
        const float dx = x - w.x, dz = z - w.z, far = dx * dx + dz * dz;
        w.turns <<= 1;
        if (!w.known) w = {x, z, 0, 0, 0, true};
        else if (far > 25 * 25 && far < 400 * 400) {  // more is a jump to another place, less is standing
            if (dx * w.dx + dz * w.dz < -0.7f * std::sqrt(far * (w.dx * w.dx + w.dz * w.dz)) && (w.dx != 0 || w.dz != 0)) w.turns |= 1;
            w.dx = dx, w.dz = dz, w.x = x, w.z = z;
        }
    }
}

// Three times or more within the last five seconds
int walking_back_and_forth() {
    int n = 0;
    for (std::uint32_t i = 2; i < kNumbers; ++i) n += g_walk[i].known && std::popcount(g_walk[i].turns & 0x3FFFFFFFu) >= 3;
    return n;
}

// ---------------------------------------------------------------- once per refresh
struct Span {  // what is counted between two lines
    Clock::time_point began;
    std::uint32_t frames = 0;
    double longest = 0;
    std::uint64_t moves = 0, refreshes = 0, left_out = 0, kept = 0;
};
Span g_ten, g_one, g_elsewhere;  // the last: menus, films and events
Clock::time_point g_said_slow;
Clock::time_point g_last, g_quiet_until;
std::uint64_t g_last_moves = 0, g_last_control = 0;
bool g_battle = false, g_fresh = true;
std::uint32_t g_hitches = 0;
std::string g_settings;

double since(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

Span begin(Clock::time_point now) {
    Span s;
    s.began = now;
    hidden::totals(s.kept, s.left_out);
    return s;
}

// Of a second that was slow: at most every three seconds, and who used the graphics card then
bool say_slow(Clock::time_point now) {
    if (since(g_said_slow, now) <= 3000) return false;
    g_said_slow = now;
    card::look();
    return true;
}

int speed_of(const Span &s) { return s.refreshes ? static_cast<int>(std::min<std::uint64_t>(100, (s.moves * 100 + s.refreshes / 2) / s.refreshes)) : 100; }

std::string crowd_text(const Span &s) {
    std::uint32_t here = 0, drawn = 0;
    for (std::uint32_t i = 0; i < people(); ++i) here += there(i);
    std::uint64_t kept = 0, left = 0;
    hidden::totals(kept, left);
    drawn = s.frames ? static_cast<std::uint32_t>((kept - s.kept) / s.frames) : 0;
    char text[200];
    const std::uint32_t out = s.frames ? static_cast<std::uint32_t>((left - s.left_out) / s.frames) : 0;
    if (kept == s.kept && left == s.left_out) std::snprintf(text, sizeof text, "%u people", here);
    else std::snprintf(text, sizeof text, "%u people, %u drawn, %u behind walls", here, drawn, out);
    return text;
}

// A log without this last line is of a session that crashed or was stopped from outside
void finish() {
    if (!g_on.exchange(false)) return;
    Job job;
    job.line = clock_text("%H:%M:%S") + "  closed normally";
    post(std::move(job));
    for (int i = 0; i < 400 && !writer().idle; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

void battle_line(const char *what) {
    const std::uint32_t man = character(0);
    const bool two = two_players();
    say(0, "%s %s, %s%s%s, tables for %s", what, here().stage ? ("stage " + std::to_string(ld8(here().stage))).c_str() : "Empires", name_of(0).c_str(), two ? " and " : "", two ? name_of(1).c_str() : "", people() > 208 ? "384 soldiers" : people() > 128 ? "192 soldiers" : "the original number");
    say(0, "   settings: %s, %s; at %.0f %.0f %.0f", settings_text().c_str(), graphics::effects_text().c_str(), ldf(man), ldf(man + 4), ldf(man + 8));
}

}  // namespace

void start(const std::string &folder) {
    const std::string wanted = os::env("DW4_PLAY_LOG");
    if (wanted == "0" || g_on || (wanted.empty() && folder.empty())) return;
    namespace fs = std::filesystem;
    std::error_code error;
    const fs::path place = os::path(wanted.empty() ? folder : wanted);
    fs::create_directories(place, error);
    std::vector<fs::path> old;
    for (fs::directory_iterator it(place, error), end; !error && it != end; it.increment(error)) {
        const std::string name = os::utf8(it->path().filename());
        if (name.rfind("play_", 0) == 0 && name.size() > 4 && name.compare(name.size() - 4, 4, ".txt") == 0) old.push_back(it->path());
    }
    std::sort(old.begin(), old.end());
    for (std::size_t i = 0; i + kKept - 1 < old.size(); ++i) fs::remove(old[i], error);
    const std::string path = os::utf8(place / ("play_" + clock_text("%Y-%m-%d_%H-%M-%S") + ".txt"));
    Writer &w = writer();
    w.file = os::open(path, "wb");
    if (!w.file) {
        std::fprintf(stderr, "[play] no play log could be made in %s\n", os::utf8(place).c_str());
        return;
    }
    std::fprintf(stderr, "[play] the play log is %s\n", path.c_str());
    std::fprintf(w.file, "Dynasty Warriors 4 Complete Edition, play log of %s (build of %s)\n"
                         "Something looks or feels wrong? Press F9.\n"
                         "The line \"MARK\" below then names the folder where that moment is kept.\n\n"
                         "f = frame, 60 are one second of the game. pictures a second: 60 is full. game speed: below 100 %% is slow motion.\n"
                         "busiest threads: near 100 %% means the processor is the limit; slow with all of them low means the graphics card is.\n"
                         "graphics card: the line after SLOW says how much of it other programs took (recording, video, other games).\n\n",
                 clock_text("%Y-%m-%d %H:%M").c_str(), __DATE__ " " __TIME__);
    std::fflush(w.file);
    std::thread(work).detach();
    g_on = true;
    // A window run ends the process itself after this call; the others return from main
    g_options.on_exit = [before = g_options.on_exit] {
        finish();
        if (before) before();
    };
    std::atexit(finish);
}

void battle_made() { g_fresh = true; }

// Which program runs and that a state was loaded is written at the next frame: before that the frame's number is still the old one
namespace {
std::string g_program, g_said_program;
bool g_program_set = false, g_loaded = false;

void say_program() {
    const bool changed = g_program != g_said_program;
    if (g_program_set && (changed || !g_loaded)) say(0, "PROGRAM %s %s", g_program.c_str(), g_loaded ? "goes on where it was left" : "starts");
    else if (g_loaded) say(0, "a saved state was loaded");
    g_said_program = g_program, g_program_set = g_loaded = false;
}
}

void program(const char *name) {
    g_crowd.clear();
    g_walk.fill({});
    g_quiet_until = Clock::now() + std::chrono::milliseconds(1500);
    g_battle = g_fresh = false;
    g_program = name, g_program_set = true;
}

// A state was loaded: the crowd is another one, and the time it took is no slowness
void forget() {
    g_crowd.clear();
    g_walk.fill({});
    g_quiet_until = Clock::now() + std::chrono::milliseconds(1500);
    g_battle = g_fresh = false;
    g_loaded = true;
}

void every_frame() {
    if (!g_on) return;
    if (g_program_set || g_loaded) say_program();
    const auto now = Clock::now();
    const double ms = g_last == Clock::time_point{} ? 0 : since(g_last, now);
    g_last = now;
    std::uint64_t moves = 0, control = 0;
    game_moves(moves, control);
    const bool moved = moves != g_last_moves;
    const std::uint64_t gap = moved ? control - g_last_control : 0;
    g_last_moves = moves;
    if (moved) g_last_control = control;
    const bool battle = moves && frame_count() - control <= 60;

    if (frame_count() % 60 == 0)
        if (std::string text = settings_text(); text != g_settings) g_settings = std::move(text), say(0, "SETTINGS %s", g_settings.c_str());

    if (battle && !g_battle) {
        if (g_fresh) battle_line("BATTLE begins:");
        else battle_line("battle goes on:");
        g_fresh = false;
        g_ten = g_one = begin(now), g_hitches = 0;
    }
    if (!battle && g_battle) say(0, "nobody in control (pause, event or end)");
    g_battle = battle;
    if (int ours = 0, others = 0; card::answered(ours, others))
        say(0, "   graphics card then: this game %d %%, other programs %d %%%s", ours, others, others >= 25 ? ": they slow it down" : "");
    if (!battle) {
        if (g_elsewhere.began == Clock::time_point{} || ms >= kStandstill) g_elsewhere = begin(now);
        ++g_elsewhere.frames, g_elsewhere.longest = std::max(g_elsewhere.longest, ms);
        if (const double wall = since(g_elsewhere.began, now); wall >= 1000) {
            if (const double rate = g_elsewhere.frames * 1000.0 / wall; rate < 50 && say_slow(now)) say(0, "SLOW outside a battle: %.0f pictures a second, longest picture %.0f ms", rate, g_elsewhere.longest);
            g_elsewhere = begin(now);
        }
        return;
    }
    g_elsewhere = {};

    if (frame_count() % kSampleFrames == 0) sample_crowd();
    if (now < g_quiet_until) {
        g_ten = g_one = begin(now);
        return;
    }
    for (Span *s : {&g_ten, &g_one}) {
        ++s->frames;
        s->longest = std::max(s->longest, ms);
        if (gap && gap <= 6) ++s->moves, s->refreshes += gap;
    }
    if (ms >= kStandstill) {
        say(0, "the game stood still for %.1f s (menu, window moved, or a hang)", ms / 1000);
        g_ten = g_one = begin(now);
        return;
    }
    if (ms >= kHitch && ++g_hitches <= 5) say(0, "HITCH one picture took %.0f ms", ms);
    // a slow second
    if (const double wall = since(g_one.began, now); wall >= 1000) {
        const double rate = g_one.frames * 1000.0 / wall;
        if ((rate < 55 || speed_of(g_one) < 93) && say_slow(now)) {
            say(0, "SLOW %.0f pictures a second, game speed %d %%, longest picture %.0f ms; %s", rate, speed_of(g_one), g_one.longest, crowd_text(g_one).c_str());
        }
        g_one = begin(now);
    }
    if (const double wall = since(g_ten.began, now); wall >= kEvery * 1000) {
        const std::uint32_t man = character(0);
        const int walkers = walking_back_and_forth();
        const std::string pacing = walkers ? "; " + std::to_string(walkers) + " walk back and forth" : "";
        say(wall, "%.0f pictures a second%s, game speed %d %%, longest %.0f ms; %s%s; health %u, at %.0f %.0f %.0f", g_ten.frames * 1000.0 / wall, shown_text().c_str(), speed_of(g_ten), g_ten.longest,
            crowd_text(g_ten).c_str(), pacing.c_str(), ld16(man + 0x1DE), ldf(man), ldf(man + 4), ldf(man + 8));
        g_ten = begin(now), g_hitches = 0;
    }
}

// A problem report is being written into this folder; on the game's thread, or on the window's when the game does not answer
void marked(const std::string &folder, bool hanging) {
    if (!g_on) return;
    static int number = 0;
    say(0, "MARK %d%s: %s", ++number, hanging ? " (the game did not answer)" : "", folder.c_str());
    g_quiet_until = Clock::now() + std::chrono::milliseconds(1500);
    if (hanging || g_crowd.empty()) return;
    battle_line("   there:");
    Job job;
    job.crowd_file = folder + "/crowd.bin";
    job.crowd.assign(std::make_move_iterator(g_crowd.begin()), std::make_move_iterator(g_crowd.end()));
    g_crowd.clear();
    post(std::move(job));
}

}  // namespace dw4ce::playlog
