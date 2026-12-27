#include "hitches.h"

#include <algorithm>
#include <utility>

#include "bind.h"
#include "loading.h"
#include "log.h"

namespace sc::hitches {
namespace {

SC_BINDINGS("hitches");
SC_CLASS(GC, "System", "GC");
SC_OPTIONAL_METHOD(CollectionCount, GC, "static System.Int32 CollectionCount(System.Int32)", int32_t(int32_t));

constexpr double kReportEvery = 60;  // seconds
constexpr double kLongMs = 30;
constexpr double kAboveUsual = 2;    // and this many times the usual frame: a slow computer has no hitch per frame

struct State {
    bool resolved = false;
    double last = -1, reportAt = -1;
    double usualMs = 0;
    uint32_t world = 0;
    int32_t collections = 0;
    int frames = 0, count = 0, mod = 0, loads = 0, memory = 0;
    double worstMs = 0;
};
State& S() {
    static auto* s = new State();
    return *s;
}

void Report(State& s) {
    if (s.count)
        LOGI("hitches: %d of %d frames above %.0f ms (worst %.0f): %d by the mod, %d while the game loaded a place, "
             "%d with a memory clean-up, %d by something else in the game",
             s.count, s.frames, kLongMs, s.worstMs, s.mod, s.loads, s.memory, s.count - s.mod - s.loads - s.memory);
    s.frames = s.count = s.mod = s.loads = s.memory = 0;
    s.worstMs = 0;
}

}  // namespace

void Update(const Frame& f, double busyMs) {
    State& s = S();
    if (!std::exchange(s.resolved, true)) {
        std::string why;
        sc_bindings.Resolve(&why);  // only something optional
    }
    const double ms = s.last < 0 ? 0 : (f.now - s.last) * 1000;
    s.last = f.now;
    const int32_t collections = CollectionCount ? CollectionCount(0) : 0;
    const bool cleaned = collections != std::exchange(s.collections, collections);
    // Only what a player at play can feel.
    if (!f.InWorld() || f.unseen || f.paused || f.world != s.world) {
        if (f.world != std::exchange(s.world, f.world)) s.usualMs = 0;
        return;
    }
    if (s.reportAt < 0) s.reportAt = f.now + kReportEvery;
    ++s.frames;
    if (s.usualMs > 0 && ms > kLongMs && ms > s.usualMs * kAboveUsual) {
        ++s.count;
        s.worstMs = std::max(s.worstMs, ms);
        if (busyMs * 3 > ms) ++s.mod;
        else if (loading::Busy()) ++s.loads;
        else if (cleaned) ++s.memory;
    }
    // A single long frame hardly moves it.
    s.usualMs = s.usualMs > 0 ? s.usualMs + (std::min(ms, 100.0) - s.usualMs) * 0.02 : ms;
    if (f.now < s.reportAt) return;
    s.reportAt = -1;
    Report(s);
}

void ForgetForTest() { S() = State(); }

}  // namespace sc::hitches
