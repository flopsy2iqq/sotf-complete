#include "stopwatch.h"

#include <windows.h>

#include <intrin.h>

#include <algorithm>
#include <cstdio>

namespace sc {
namespace {

int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
// In units of the time stamp counter, whatever speed the core has.
uint64_t Ran() {
    ULONG64 cycles = 0;
    return QueryThreadCycleTime(GetCurrentThread(), &cycles) ? cycles : 0;
}

}  // namespace

void Stopwatch::Restart() {
    start_ = Now();
    clock_ = __rdtsc();
    ran_ = Ran();
}

double Stopwatch::Ms() const {
    LARGE_INTEGER perSecond;
    QueryPerformanceFrequency(&perSecond);
    return static_cast<double>(Now() - start_) * 1000 / static_cast<double>(perSecond.QuadPart);
}

double Stopwatch::WaitedMs() const {
    const uint64_t passed = __rdtsc() - clock_, ran = Ran();
    if (ran == 0 || ran_ == 0 || passed == 0) return 0;
    return Ms() * std::clamp(1 - static_cast<double>(ran - ran_) / static_cast<double>(passed), 0.0, 1.0);
}

std::string Stopwatch::Text() const {
    char text[64];
    const double ms = Ms(), waited = std::min(WaitedMs(), ms);
    std::snprintf(text, sizeof(text), waited >= 1 ? "%.1f ms, %.1f of them waiting" : "%.1f ms", ms, waited);
    return text;
}

}  // namespace sc
