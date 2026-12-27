#include "clock.h"

#include <windows.h>

#include <atomic>

namespace sc {
namespace {
std::atomic<double (*)()> g_clock{nullptr};
}

double RealSeconds() {
    if (const auto clock = g_clock.load(std::memory_order_relaxed)) return clock();
    static const double perTick = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * perTick;
}

void SetRealSecondsForTest(double (*seconds)()) { g_clock = seconds; }

}  // namespace sc
