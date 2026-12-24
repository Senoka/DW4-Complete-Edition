// Dynasty Warriors 4 Complete Edition: who keeps the graphics card busy, for the play log. Windows shares the card out evenly between programs, whatever
// priority they ask for (tried 2026-12-24: neither the program's nor the queue's changes anything), so others at work can slow the game down to a third while
// all its threads sleep. Only numbers are kept, no names of programs: play logs are sent to other people.
#include "dw4ce.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace dw4ce::card {
namespace {

std::atomic<int> g_answer{-1};  // ours * 1000 + the others', in percent
std::atomic<bool> g_looking{false};

template <class F> F *entry(HMODULE from, const char *name) { return reinterpret_cast<F *>(reinterpret_cast<void *>(GetProcAddress(from, name))); }

int measure() {
    const HMODULE pdh = LoadLibraryW(L"pdh.dll");
    if (!pdh) return -1;
    const auto open = entry<decltype(PdhOpenQueryW)>(pdh, "PdhOpenQueryW");
    const auto add = entry<decltype(PdhAddEnglishCounterW)>(pdh, "PdhAddEnglishCounterW");
    const auto collect = entry<decltype(PdhCollectQueryData)>(pdh, "PdhCollectQueryData");
    const auto read = entry<decltype(PdhGetFormattedCounterArrayW)>(pdh, "PdhGetFormattedCounterArrayW");
    const auto close = entry<decltype(PdhCloseQuery)>(pdh, "PdhCloseQuery");
    if (!open || !add || !collect || !read || !close) return -1;
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER counter = nullptr;
    if (open(nullptr, 0, &query) != ERROR_SUCCESS) return -1;
    int answer = -1;
    DWORD bytes = 0, count = 0;
    std::vector<unsigned char> room;
    if (add(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter) == ERROR_SUCCESS && collect(query) == ERROR_SUCCESS) {
        Sleep(1000);
        if (collect(query) == ERROR_SUCCESS && read(counter, PDH_FMT_DOUBLE, &bytes, &count, nullptr) == static_cast<PDH_STATUS>(PDH_MORE_DATA)) {
            room.resize(bytes);
            const auto items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(room.data());
            if (read(counter, PDH_FMT_DOUBLE, &bytes, &count, items) == ERROR_SUCCESS) {
                struct Use { double ours = 0, others = 0; };
                std::map<std::wstring, Use> engines;  // "pid_<number>_<card and part of it>"
                for (DWORD i = 0; i < count; ++i) {
                    const wchar_t *name = items[i].szName, *rest = std::wcsncmp(name, L"pid_", 4) ? nullptr : std::wcschr(name + 4, L'_');
                    if (!rest || items[i].FmtValue.CStatus != ERROR_SUCCESS) continue;
                    Use &u = engines[rest];
                    (std::wcstoul(name + 4, nullptr, 10) == GetCurrentProcessId() ? u.ours : u.others) += items[i].FmtValue.doubleValue;
                }
                Use most;  // the part the game draws with
                for (const auto &[part, u] : engines)
                    if (u.ours > most.ours) most = u;
                if (most.ours > 0) answer = static_cast<int>(std::min(most.ours, 100.0) + 0.5) * 1000 + static_cast<int>(std::min(most.others, 100.0) + 0.5);
            }
        }
    }
    close(query);
    return answer;
}

}  // namespace

// Looks for a second, beside the game; answered() has the numbers afterwards, once
void look() {
    if (g_looking.exchange(true)) return;
    std::thread([] { g_answer = measure(), g_looking = false; }).detach();
}

bool answered(int &ours, int &others) {
    const int a = g_answer.exchange(-1);
    if (a < 0) return false;
    ours = a / 1000, others = a % 1000;
    return true;
}

}  // namespace dw4ce::card
#else
namespace dw4ce::card {
void look() {}
bool answered(int &, int &) { return false; }
}  // namespace dw4ce::card
#endif
