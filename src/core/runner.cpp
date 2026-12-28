#include "runner.h"

#include <algorithm>
#include <map>
#include <utility>

#include "clock.h"
#include "guard.h"
#include "settings.h"
#include "stopwatch.h"

namespace sc::runner {
namespace {

// Ticks that took long enough to be a hitch.
struct Slow {
    int count = 0;
    double worst = 0;   // ms
    double waited = 0;  // of the worst: ms in which it did not run (stopwatch.h)
    void Note(double ms, double waiting = 0) {
        if (ms <= kSlowTickMs) return;
        ++count;
        if (ms <= worst) return;
        worst = ms;
        waited = std::min(waiting, ms);
    }
};

struct Slot {
    State state = State::kOff;
    std::string reason;
    std::string missing;       // why it could not be resolved
    bool resolved = false, resolveTried = false;
    bool allowed = false;      // by the settings, the other mods and the role
    bool active = false;       // has ticked since the last Reset
    int strikes = 0;
    double restUntil = 0;
    double next = 0;
    float dt = 0, gameDt = 0;  // since its last tick
    float slowdown = 0;        // extra seconds between ticks while it is too expensive
    // Cost in the running window and the average of the last whole one.
    double spent = 0, worst = 0;
    int ticks = 0;
    float averageMs = 0, tickMs = 0;
    Slow slow, hidden;         // since the last cost line; hidden: while the screen was black
};

struct Runner {
    std::map<const Feature*, Slot> slots;
    double (*clock)() = nullptr;
    double windowStart = -1, statsAt = -1;
    int frames = 0;
    double coreSpent = 0, coreNow = 0;
    float coreMs = 0;
    Slow coreSlow, coreHidden;
    uint32_t world = 0;
    bool decide = true;
    bool suspended = false;
    Role role = Role::kSingle;
};
Runner& R() {
    static auto* r = new Runner();
    return *r;
}

double Clock() { return R().clock ? R().clock() : RealSeconds(); }

void SetState(const Feature& f, Slot& s, State state, const std::string& reason = {}) {
    if (s.state == state && s.reason == reason) return;
    const State before = s.state;
    s.state = state;
    s.reason = reason;
    if (state == State::kWaiting || state == State::kRunning) {
        // Entering and leaving a world is not worth a line.
        if (before != State::kWaiting && before != State::kRunning) LOGI("%s: on", f.Id());
    } else {
        LOGI("%s: %s%s%s", f.Id(), StateText(state), reason.empty() ? "" : ": ", reason.c_str());
    }
}

void Reset(Feature& f, Slot& s) {
    if (!s.active) return;
    s.active = false;
    s.dt = s.gameDt = 0;
    const GuardResult r = Guarded([&] { f.Reset(); });
    if (!r) LOGE("%s: reset: %s", f.Id(), r.what.c_str());
}

void Failed(Feature& f, Slot& s, const char* stage, const GuardResult& r, double now) {
    LOGE("%s: %s: %s", f.Id(), stage, r.what.c_str());
    Reset(f, s);
    if (r.fault == Fault::kCrash || ++s.strikes >= kStrikes) {
        SetState(f, s, State::kFailed, r.what);
    } else {
        s.restUntil = now + kRestSeconds;
        SetState(f, s, State::kResting, r.what);
    }
}

// Names are looked up when a feature is first on, not for those that never are.
bool Resolve(Feature& f, Slot& s) {
    if (s.resolveTried) {
        if (!s.resolved) SetState(f, s, State::kUnavailable, s.missing);
        return s.resolved;
    }
    s.resolveTried = true;
    std::string error;
    const GuardResult r = Guarded([&] {
        s.resolved = !f.Info().bindings || f.Info().bindings->Resolve(&error);
        for (const auto need : f.Info().needs) s.resolved = s.resolved && need(&error);
        s.resolved = s.resolved && f.Resolve(&error);
    });
    if (!r) {
        s.resolved = false;
        error = r.what;
    }
    s.missing = error.empty() ? "no reason given" : error;
    if (!s.resolved) SetState(f, s, State::kUnavailable, s.missing);
    return s.resolved;
}

// Whether the settings, the other mods and the role let the feature run.
bool Allowed(Feature& f, Slot& s, const Frame& frame) {
    const Mode mode = settings::Get().enabled || f.Info().evenWhenOff ? settings::ModeOf(f) : Mode::kOff;
    if (mode == Mode::kOff) {
        SetState(f, s, State::kOff);
        s.strikes = 0;  // off and on again is a new chance
        return false;
    }
    if (mode == Mode::kOn) {
        for (const char* mod : f.Info().yields) {
            if (!compat::Loaded(mod)) continue;
            SetState(f, s, State::kYields, "to " + settings::YieldNames(f));
            return false;
        }
    }
    if (s.state == State::kUnavailable || s.state == State::kFailed) return false;
    if (f.Info().kind == Kind::kHost && !frame.IsHost()) {
        SetState(f, s, State::kNotHost);
        return false;
    }
    return Resolve(f, s);
}

// Moves the camera or reads keys: a skipped frame would show.
bool NeverSlower(const Feature& f) { return f.Info().always || f.Info().everyFrame; }

// Runs a feature so rarely that it comes to targetMs per frame.
void SlowDown(const Feature& f, Slot& s, float targetMs, double frameSeconds) {
    if (NeverSlower(f) || targetMs <= 0) return;  // what takes no time gains none
    const float wanted = std::min(static_cast<float>(frameSeconds * s.tickMs / targetMs), 1.0f);
    if (wanted <= std::max(s.slowdown, f.Info().interval)) return;
    s.slowdown = wanted;
    LOGW("%s: takes %.2f ms per frame, now runs every %.0f ms", f.Id(), s.averageMs, wanted * 1000);
}

// Back to full speed when its ticks have become cheap enough for that: at once,
// or in steps when it would come close to the limit.
void SpeedUp(const Feature& f, Slot& s, double frameSeconds) {
    if (s.slowdown <= 0) return;
    const float full = s.tickMs * static_cast<float>(frameSeconds / std::max<double>(f.Info().interval, frameSeconds));
    if (full >= kThrottleMs || TotalMs() - s.averageMs + full > kBudgetMs) return;
    s.slowdown = full > 0.8f * kThrottleMs && s.slowdown > 0.02f ? s.slowdown / 2 : 0;
    if (s.slowdown <= 0) LOG_LIMITED(Info, 50, "%s: takes %.2f ms per tick, runs at full speed again", f.Id(), s.tickMs);
}

void ForgetWindow(double now) {
    Runner& r = R();
    for (auto& [f, s] : r.slots) {
        s.spent = 0;
        s.ticks = 0;
    }
    r.coreSpent = 0;
    r.frames = 0;
    r.windowStart = now;
}

void EndWindow(double now) {
    Runner& r = R();
    const double frameSeconds = (now - r.windowStart) / r.frames;
    for (auto& [f, s] : r.slots) {
        s.averageMs = static_cast<float>(s.spent * 1000 / r.frames);
        s.tickMs = s.ticks ? static_cast<float>(s.spent * 1000 / s.ticks) : 0;
    }
    const Feature* dearest = nullptr;  // of those that can give way
    for (auto& [f, s] : r.slots) {
        if (s.averageMs > kThrottleMs) SlowDown(*f, s, kThrottleMs / 2, frameSeconds);
        else SpeedUp(*f, s, frameSeconds);
        if (!NeverSlower(*f) && (!dearest || s.averageMs > r.slots[dearest].averageMs)) dearest = f;
    }
    // All of them together over the budget: the dearest gives way.
    if (dearest && TotalMs() > kBudgetMs) {
        Slot& s = r.slots[dearest];
        SlowDown(*dearest, s, s.averageMs / 2, frameSeconds);
    }
    r.coreMs = static_cast<float>(r.coreSpent / r.frames);
    ForgetWindow(now);
}

// "living_fire 2 (worst 3.1), ..." of all that had slow ticks, the worst first.
std::string SlowTicks(Slow Slot::* which, const Slow& core) {
    std::vector<std::pair<const char*, Slow>> list;
    if (core.count) list.emplace_back("the core", core);
    for (const auto& [f, s] : R().slots)
        if ((s.*which).count) list.emplace_back(f->Id(), s.*which);
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second.worst > b.second.worst; });
    std::string out;
    for (const auto& [name, slow] : list) {
        char text[128];
        std::snprintf(text, sizeof(text), "%s%s %d (worst %.1f", out.empty() ? "" : ", ", name, slow.count, slow.worst);
        out += text;
        if (slow.waited >= 1) std::snprintf(text, sizeof(text), ", %.1f of it waiting)", slow.waited);
        else std::snprintf(text, sizeof(text), ")");
        out += text;
    }
    return out.empty() ? "none" : out;
}

void WriteStats(const Frame& frame) {
    std::vector<std::pair<float, const Feature*>> costs;
    for (const auto& [f, s] : R().slots)
        if (s.averageMs > 0) costs.emplace_back(s.averageMs, f);
    std::sort(costs.begin(), costs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string top;
    for (size_t i = 0; i < costs.size() && i < 3; ++i) {
        char text[96];
        const Slot& s = R().slots[costs[i].second];
        std::snprintf(text, sizeof(text), "%s%s %.3f (worst %.2f)", i ? ", " : "", costs[i].second->Id(),
                      costs[i].first, s.worst * 1000);
        top += text;
    }
    LOGI("cost: %.3f ms per frame and %.3f for the core, quality %s; %s", TotalMs(), R().coreMs, TierText(frame.tier),
         top.empty() ? "nothing ran" : top.c_str());
    // The proof that nothing of the mod can be felt: whose ticks were long enough to be a hitch.
    LOGI("ticks above %.0f ms: %s; behind the black screen: %s", kSlowTickMs,
         SlowTicks(&Slot::slow, R().coreSlow).c_str(), SlowTicks(&Slot::hidden, R().coreHidden).c_str());
    for (auto& [f, s] : R().slots) {
        s.worst = 0;
        s.slow = s.hidden = {};
    }
    R().coreSlow = R().coreHidden = {};
}

}  // namespace

const char* StateText(State state) {
    switch (state) {
        case State::kOff: return "off";
        case State::kYields: return "gives way";
        case State::kNotHost: return "off, only the host can run it";
        case State::kUnavailable: return "not available in this version of the game";
        case State::kWaiting: return "waits for a world";
        case State::kRunning: return "running";
        case State::kResting: return "resting after an error";
        case State::kFailed: return "switched off after an error";
    }
    return "?";
}

void Tick(const Frame& frame) {
    Runner& r = R();
    const double start = Clock();
    if (r.windowStart < 0) r.windowStart = r.statsAt = start;
    if (frame.world != r.world) {  // what was dear in the last one need not be so in this
        r.world = frame.world;
        for (auto& [f, s] : r.slots) s.slowdown = 0;
        ForgetWindow(start);
    }
    const double core = std::exchange(r.coreNow, 0.0);
    (frame.unseen ? r.coreHidden : r.coreSlow).Note(core);
    if (!frame.unseen) r.coreSpent += core;
    unity::SearchMoment(frame.world, frame.place == Place::kMenu || frame.unseen || frame.paused);
    double starting = 0;  // ms that features took for their first ticks in this frame
    const Stopwatch frameWatch;
    double waitedBefore = 0;
    if (frame.role != r.role) {
        r.role = frame.role;
        r.decide = true;
    }
    const auto waits = [&](const Feature& f) {
        return (r.suspended && !f.Info().always) || (!frame.InWorld() && !f.Info().inMenu);
    };
    // First whatever ends, then whatever begins: two features may change the same
    // values of the game, one with the low preset and one with the high ones,
    // and the second has to find the game's own.
    for (Feature* f : Feature::All()) {
        Slot& s = r.slots[f];
        if (r.decide) s.allowed = Allowed(*f, s, frame);
        if (!s.allowed || waits(*f)) Reset(*f, s);
    }
    r.decide = false;
    Frame own;
    for (Feature* f : Feature::All()) {
        Slot& s = r.slots[f];
        if (!s.allowed) continue;
        switch (s.state) {
            case State::kUnavailable:
            case State::kFailed:
                continue;
            case State::kResting:
                if (frame.now < s.restUntil) continue;
                break;
            default:
                break;
        }
        if (waits(*f)) {
            SetState(*f, s, State::kWaiting);
            s.next = 0;
            continue;
        }
        SetState(*f, s, State::kRunning);
        // The first tick looks for things and makes objects. When a world is
        // entered all features have theirs: they take turns, so that it is many
        // short frames and not a long one.
        const bool first = !s.active;
        if (first && !f->Info().always && starting > (frame.unseen ? kUnseenFirstTicksMs : kFirstTicksMs)) continue;
        if (s.active) {
            s.dt += frame.dt;
            s.gameDt += frame.gameDt;
        } else {
            s.dt = frame.dt;
            s.gameDt = frame.gameDt;
        }
        const float interval = std::max(f->Info().interval, s.slowdown);
        if (interval > 0) {
            if (frame.now < s.next) continue;
            s.next = frame.now + interval;
        }
        s.active = true;
        own = frame;
        own.dt = std::exchange(s.dt, 0.0f);
        own.gameDt = std::exchange(s.gameDt, 0.0f);
        const double before = Clock();
        const GuardResult result = Guarded([&] { f->Tick(own); });
        const double took = Clock() - before;
        if (first && !f->Info().always) starting += took * 1000;
        if (took * 1000 > kSlowTickMs) {
            // All fast ticks before it waited for nothing, so it is this one's.
            const double waited = r.clock ? 0 : frameWatch.WaitedMs();
            (frame.unseen ? s.hidden : s.slow).Note(took * 1000, waited - std::exchange(waitedBefore, waited));
        }
        if (!frame.unseen) s.worst = std::max(s.worst, took);
        // What nobody sees and what happens once is no reason to run it less often.
        if (!frame.unseen && !first) {
            s.spent += took;
            ++s.ticks;
        }
        if (!result) Failed(*f, s, "tick", result, frame.now);
    }
    const double now = Clock();
    if (!frame.unseen) ++r.frames;
    else if (r.frames == 0) r.windowStart = now;  // averages are of frames that are seen
    if (r.frames && now - r.windowStart >= kWindow) EndWindow(now);
    if (now - r.statsAt >= kStatsEvery) {
        r.statsAt = now;
        WriteStats(frame);
    }
}

Status StatusOf(const Feature& feature) {
    const auto it = R().slots.find(&feature);
    if (it == R().slots.end()) return {};
    const Slot& s = it->second;
    return {s.state, s.reason, s.averageMs, std::max(feature.Info().interval, s.slowdown)};
}

float TotalMs() {
    float sum = 0;
    for (const auto& [f, s] : R().slots)
        if (!f->Info().tool) sum += s.averageMs;
    return sum;
}

void Suspend(bool suspended) {
    if (R().suspended == suspended) return;
    R().suspended = suspended;
    LOGI("features %s", suspended ? "suspended" : "on again");
}
bool Suspended() { return R().suspended; }

void NoteCoreCost(double milliseconds) { R().coreNow += milliseconds; }

void SettingsChanged() { R().decide = true; }

void ResetAll(const char* why) {
    LOGI("features reset: %s", why);
    for (Feature* f : Feature::All()) Reset(*f, R().slots[f]);
}

void SetClockForTest(double (*seconds)()) { R().clock = seconds; }

void ForgetForTest() {
    for (Feature* f : Feature::All()) Reset(*f, R().slots[f]);
    R() = Runner();
}

}  // namespace sc::runner
