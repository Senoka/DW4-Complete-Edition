// Dynasty Warriors 4 Complete Edition: the helping threads (dw4ce_crew.hpp).
//
// Every worker has a part of the jobs of his own, always the same one: what a job works on (a person's bones) is then still in the cache of
// that core from the frame before. Who is through with his part takes from the parts of the others, so a helper that wakes up late costs
// nothing but his help, and the caller works too. Between two announcements the helpers sleep.
//
// A part is one word: which announcement it belongs to, where it ends and the next free job. Whoever adds one to it gets a job, or learns that
// none is left. A job that was handed out is not finished, so its announcement is still the one in force and g_job is its own.
//
// Tests: DW4_CREW=<how many together>, DW4_CREW_LOG=1 how long a piece of work took and who did it.

#include "dw4ce_crew.hpp"

#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace dw4ce::crew {

namespace {

using Clock = std::chrono::steady_clock;
double ms(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

struct alignas(64) Part {
    std::atomic<std::uint64_t> word{0};  // bits 0 to 15 the next job, 16 to 31 the end, 32 up which announcement
};
Part g_parts[kMost];
alignas(64) std::atomic<std::uint32_t> g_finished{0};   // jobs done of this announcement
alignas(64) std::atomic<std::uint32_t> g_announced{0};  // what the helpers sleep on
void (*g_job)(std::uint32_t, std::uint32_t) = nullptr;

void sleep_until_changed(std::uint32_t seen) {
#ifdef _WIN32
    WaitOnAddress(&g_announced, &seen, sizeof seen, INFINITE);
#else
    g_announced.wait(seen);
#endif
}

void wake_all() {
#ifdef _WIN32
    WakeByAddressAll(&g_announced);
#else
    g_announced.notify_all();
#endif
}

std::uint32_t work(std::uint32_t worker) {
    const std::uint32_t people = size();
    std::uint32_t did = 0;
    for (std::uint32_t k = 0; k < people; ++k) {
        std::atomic<std::uint64_t> &part = g_parts[(worker + k) % people].word;
        for (;; ++did) {
            const std::uint64_t t = part.fetch_add(1, std::memory_order_acq_rel);
            const std::uint32_t next = t & 0xFFFFu, end = t >> 16 & 0xFFFFu;
            if (next >= end) break;
            g_job(next, worker);
            g_finished.fetch_add(1, std::memory_order_release);
        }
    }
    return did;
}

void helper(std::uint32_t worker) {
    ps2::tune_helper_thread();
    std::uint32_t seen = 0;
    for (;;) {
        const std::uint32_t now = g_announced.load(std::memory_order_acquire);
        if (now == seen) {
            sleep_until_changed(seen);
            continue;
        }
        seen = now;
        work(worker);
    }
}

}  // namespace

std::uint32_t size() {
    static const std::uint32_t people = [] {
        std::uint32_t logical = std::thread::hardware_concurrency();
#ifdef _WIN32
        // those it may really use: somebody may have held the game to a few
        if (DWORD_PTR ours = 0, all = 0; GetProcessAffinityMask(GetCurrentProcess(), &ours, &all) && ours) logical = std::min(logical, static_cast<std::uint32_t>(std::popcount(static_cast<unsigned long long>(ours))));
#endif
        // the game keeps three threads busy by itself: its own, the vector unit's and the one that draws
        std::uint32_t n = logical >= 16 ? 6 : logical >= 12 ? 4 : logical >= 8 ? 3 : logical >= 6 ? 2 : 1;
        if (const std::string v = ps2::os::env("DW4_CREW"); !v.empty()) n = static_cast<std::uint32_t>(std::clamp(std::atoi(v.c_str()), 0, static_cast<int>(kMost))), n = std::max(n, 1u);
        for (std::uint32_t i = 1; i < n; ++i) std::thread(helper, i).detach();
        return n;
    }();
    return people;
}

void run(std::uint32_t count, void (*job)(std::uint32_t, std::uint32_t)) {
    if (!count) return;
    static std::uint32_t number = 0;
    const auto began = Clock::now();
    ++number;
    g_job = job;
    g_finished.store(0, std::memory_order_relaxed);
    const std::uint32_t people = size();
    for (std::uint32_t i = 0; i < people; ++i)
        g_parts[i].word.store(static_cast<std::uint64_t>(number) << 32 | static_cast<std::uint64_t>(count * (i + 1) / people) << 16 | count * i / people, std::memory_order_release);
    if (people > 1) {
        g_announced.store(number, std::memory_order_release);
        wake_all();
    }
    const std::uint32_t own = work(0);
    const auto worked = Clock::now();
    while (g_finished.load(std::memory_order_acquire) != count) {
#if defined(__x86_64__)
        __builtin_ia32_pause();
#else
        std::this_thread::yield();
#endif
    }
    static const bool log = !ps2::os::env("DW4_CREW_LOG").empty();
    if (!log) return;
    static double all = 0, waited = 0;
    static std::uint64_t jobs = 0, mine = 0;
    all += ms(Clock::now() - began), waited += ms(Clock::now() - worked), jobs += count, mine += own;
    if (number % 60) return;
    std::fprintf(stderr, "[crew] %u together: %.2f ms for %.0f jobs, the caller did %.0f and waited %.2f ms\n", size(), all / 60, static_cast<double>(jobs) / 60, static_cast<double>(mine) / 60, waited / 60);
    all = waited = 0, jobs = mine = 0;
}

}  // namespace dw4ce::crew
