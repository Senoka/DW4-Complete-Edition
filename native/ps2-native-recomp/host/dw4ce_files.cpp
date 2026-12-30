// The files beside the memory card (weapons, squads) are written on a thread of their own. Forcing a file onto the disk takes as long as the disk and the virus scanner
// like, and until 1.22 the game stood still meanwhile: at every weapon picked up, and at every tenth one beaten by a squad.
// Only the newest content of a file counts: what still waits is replaced by it. The end of the program and whoever reads the file wait until it is written.
#include "dw4ce_files.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <thread>

#include "ps2/os.hpp"
#include "ps2/system.hpp"

namespace dw4ce::files {
namespace {

struct Writer {
    std::mutex lock;
    std::condition_variable work, idle;
    std::map<std::string, std::vector<std::uint8_t>> waiting;
    bool busy = false, end = false;
    std::thread thread;

    void run() {
        static const bool log = std::getenv("DW4_FILE_LOG") != nullptr;
        std::unique_lock hold(lock);
        for (;;) {
            work.wait(hold, [&] { return end || !waiting.empty(); });
            if (waiting.empty()) return;
            auto one = waiting.extract(waiting.begin());
            busy = true;
            hold.unlock();
            const auto began = std::chrono::steady_clock::now();
            std::string why;
            const bool ok = ps2::os::replace_file(one.key(), one.mapped().data(), one.mapped().size(), &why);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
            if (!ok) std::fprintf(stderr, "[files] %s\n", why.c_str());
            else if (log || ms > 100) std::fprintf(stderr, "[files] %u bytes written in %.1f ms, beside the game\n", static_cast<unsigned>(one.mapped().size()), ms);
            hold.lock();
            busy = false;
            idle.notify_all();
        }
    }
    void wait() {
        std::unique_lock hold(lock);
        idle.wait(hold, [&] { return waiting.empty() && !busy; });
    }
    ~Writer() {
        {
            std::lock_guard hold(lock);
            end = true;
        }
        work.notify_all();
        if (thread.joinable()) thread.join();
    }
};
Writer &writer() {
    static Writer w;
    return w;
}

}  // namespace

void keep(const std::string &path, std::vector<std::uint8_t> content) {
    Writer &w = writer();
    {
        std::lock_guard hold(w.lock);
        w.waiting[path] = std::move(content);
        if (!w.thread.joinable()) {
            // the window ends the process without looking back, but asks this first
            ps2::g_options.on_exit = [before = ps2::g_options.on_exit] {
                settle();
                if (before) before();
            };
            w.thread = std::thread([&w] { w.run(); });
        }
    }
    w.work.notify_one();
}

void settle() { writer().wait(); }

}  // namespace dw4ce::files
