#include "quality.h"

#include <algorithm>
#include <cmath>

#include "guard.h"
#include "log.h"
#include "settings.h"
#include "unity.h"

namespace sc {

struct FrameTiming {
    // cpuMain and cpuRender are without waiting for each other or for Present.
    double cpu, cpuMain, cpuPresentWait, cpuRender, gpu;
    uint64_t start, firstSubmit, present, complete;
    float heightScale, widthScale;
    uint32_t syncInterval, pad;
};
SC_VALUE_TYPE(FrameTiming, "UnityEngine.FrameTiming", 88);

namespace quality {
namespace {

SC_BINDINGS("core: quality");
SC_CLASS(Timing, "UnityEngine", "FrameTiming");
SC_CLASS(Timings, "UnityEngine", "FrameTimingManager");
SC_METHOD(Capture, Timings, "static System.Void CaptureFrameTimings()", void());
SC_METHOD(Latest, Timings, "static System.UInt32 GetLatestTimings(System.UInt32, UnityEngine.FrameTiming[])",
          uint32_t(uint32_t, Obj*));
SC_CLASS(SystemInfo, "UnityEngine", "SystemInfo");
SC_METHOD(VideoMemory, SystemInfo, "static System.Int32 get_graphicsMemorySize()", int32_t());

constexpr int kEveryFrames = 8;  // a sample is enough

struct State {
    bool started = false, works = false;
    Governor governor;
    ManagedRef timings;
    float gpuMs = 0, cpuMs = 0;
    Tier reported = Tier::kMedium;
};
State& S() {
    static auto* s = new State();
    return *s;
}

const char* TierText(Tier t) { return t == Tier::kLow ? "low" : t == Tier::kMedium ? "medium" : "high"; }

void Start() {
    State& s = S();
    s.started = true;
    int mb = 0;
    const GuardResult r = Guarded([&] {
        std::string why;
        if (!sc_bindings.Resolve(&why)) throw std::runtime_error(why);
        mb = VideoMemory();
        s.timings.Set(Il2CppApi::Get().NewArray(Timing.Get(), 1));
        s.works = true;
    });
    if (!r) LOGW("quality: the graphics card's time is not measured: %s", r.what.c_str());
    s.governor = Governor(mb);
    s.reported = s.governor.Current();
    LOGI("quality: %d MB of video memory, starting at %s", mb, TierText(s.reported));
}

void Measure() {
    State& s = S();
    const GuardResult r = Guarded([&] {
        Capture();
        if (Latest(1, s.timings.Get()) == 0) return;
        const FrameTiming& t = unity::ArrayItems<FrameTiming>(s.timings.Get())[0];
        const auto keep = [](double ms, float* to) {
            if (std::isfinite(ms) && ms > 0 && ms < 1000) *to = static_cast<float>(ms);
        };
        keep(t.gpu, &s.gpuMs);
        keep(std::max(t.cpuMain, t.cpuRender), &s.cpuMs);
    });
    if (!r) {
        s.works = false;
        s.gpuMs = s.cpuMs = 0;
        LOGW("quality: measuring stopped: %s", r.what.c_str());
    }
}

}  // namespace

Governor::Governor(int mb) {
    most_ = mb <= 0 || mb >= 5000 ? Tier::kHigh : mb >= 3500 ? Tier::kMedium : Tier::kLow;
    tier_ = std::min(most_, Tier::kMedium);
}

Tier Governor::Update(double now, float gpuMs, float cpuMs) {
    if (last_ < 0) {
        gpu_ = gpuMs;
        cpu_ = cpuMs;
        last_ = changed_ = now;
        return tier_;
    }
    // An average over some ten seconds: a stutter must not count.
    const float dt = static_cast<float>(now - last_);
    gpu_ = Glide(gpu_, gpuMs, 30, dt);
    cpu_ = Glide(cpu_, cpuMs, 30, dt);
    last_ = now;
    if (gpu_ >= kGpuPlentyMs || cpu_ >= kCpuPlentyMs) {
        goodSince_ = -1;
    } else if (goodSince_ < 0) {
        goodSince_ = now;
    }
    if (now - changed_ < kHoldSeconds) return tier_;
    if ((gpu_ > kGpuSlowMs || cpu_ > kCpuSlowMs) && tier_ > Tier::kLow) {
        tier_ = static_cast<Tier>(static_cast<int>(tier_) - 1);
        changed_ = now;
        notUpBefore_ = now + kAfterStepDown;
    } else if (goodSince_ >= 0 && now - goodSince_ >= kHoldSeconds && tier_ < most_ && now >= notUpBefore_) {
        tier_ = static_cast<Tier>(static_cast<int>(tier_) + 1);
        changed_ = now;
    }
    return tier_;
}

Tier Update(const Frame& frame) {
    State& s = S();
    if (!s.started) Start();
    // Only time spent playing says anything; a tick after a hitch does not.
    if (frame.InWorld() && !frame.paused && frame.dt > 0 && frame.dt < 0.1f) {
        if (s.works && frame.number % kEveryFrames == 0) Measure();
        const float frameMs = frame.dt * 1000;
        // A thread cannot be busy for longer than the frame lasts.
        s.governor.Update(frame.now, s.gpuMs > 0 ? s.gpuMs : frameMs * kGpuPart,
                          s.cpuMs > 0 ? std::min(s.cpuMs, frameMs) : frameMs);
    }
    const int chosen = settings::Get().quality;
    const Tier tier = chosen == 0 ? s.governor.Current() : static_cast<Tier>(chosen - 1);
    if (tier != s.reported) {
        LOGI("quality: %s (graphics card %.1f ms, processor %.1f ms per frame)", TierText(tier), s.gpuMs, s.cpuMs);
        s.reported = tier;
    }
    return tier;
}

float GpuMs() { return S().gpuMs; }
float CpuMs() { return S().cpuMs; }

void ForgetForTest() { S() = State(); }

}  // namespace quality
}  // namespace sc
