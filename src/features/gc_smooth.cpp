// The clean-up of the game's memory takes the same small share of every frame.
//
// The game cleans up in steps already (boot.config: gc-max-time-slice=3), but
// a step may take 3 ms, a fifth of a frame at 60 frames per second, on every
// frame until the clean-up is done. The work is the same in smaller steps, so
// this does not raise the average; it takes the dips out of it. The step
// follows the frame time, so that the time per second is the same at any rate
// and a slow computer does not fall behind.
#include "feature.h"

#include <cmath>

#include "speed_rules.h"

namespace sc {
namespace {

SC_BINDINGS("gc_smooth");
SC_ENGINE_ICALL(IsIncremental, "static System.Boolean UnityEngine.Scripting.GarbageCollector::get_isIncremental()",
                bool());
SC_ENGINE_ICALL(SliceNs, "static System.UInt64 UnityEngine.Scripting.GarbageCollector::get_incrementalTimeSliceNanoseconds()",
                uint64_t());
SC_ENGINE_ICALL(SetSliceNs,
                "static System.Void UnityEngine.Scripting.GarbageCollector::set_incrementalTimeSliceNanoseconds(System.UInt64)",
                void(uint64_t));
SC_CLASS(GC, "System", "GC");
SC_OPTIONAL_METHOD(CollectionCount, GC, "static System.Int32 CollectionCount(System.Int32)", int32_t(int32_t));

constexpr double kReportAfter = 600;

class GcSmooth final : public Feature {
public:
    GcSmooth()
        : Feature({.id = "gc_smooth",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Even memory clean-up", "Ровная очистка памяти"},
                   .help = {"The game cleans up its memory in steps of up to 3 ms per frame. The steps become "
                            "smaller, so that the frame rate dips less while it does",
                            "Игра чистит память шагами до 3 мс за кадр. Шаги становятся меньше, и частота кадров "
                            "в это время проседает слабее"},
                   .interval = 1,
                   .bindings = &sc_bindings}) {}

    bool Resolve(std::string* error) override {
        if (IsIncremental()) return true;
        *error = "this build of the game does not clean up in steps";
        return false;
    }

    void Tick(const Frame& frame) override {
        const uint64_t frames = frame.number - lastNumber_;
        const double seconds = frame.now - lastNow_;
        const bool first = lastNumber_ == 0;
        lastNumber_ = frame.number;
        lastNow_ = frame.now;
        if (first || frames == 0 || seconds <= 0 || seconds > 5) return;
        frameMs_ = Glide(frameMs_ > 0 ? frameMs_ : static_cast<float>(seconds * 1000 / static_cast<double>(frames)),
                         static_cast<float>(seconds * 1000 / static_cast<double>(frames)), 10,
                         static_cast<float>(seconds));
        const uint64_t now = SliceNs();
        if (!held_ || now != written_) base_ = now;
        const float wantedMs = speed::GcSliceMs(frameMs_);
        // Never more than the game allows, and no write for a small change.
        const uint64_t wanted = std::min(base_, static_cast<uint64_t>(wantedMs * 1e6f));
        if (!held_ || std::fabs(static_cast<double>(wanted) - static_cast<double>(now)) > 0.1 * static_cast<double>(now)) {
            SetSliceNs(wanted);
            written_ = wanted;
        } else {
            written_ = now;
        }
        if (!held_) {
            LOGI("gc_smooth: %.2f ms per frame instead of %.2f ms", static_cast<double>(wanted) / 1e6,
                 static_cast<double>(base_) / 1e6);
            startedAt_ = frame.now;
            if (CollectionCount) collections_ = CollectionCount(0);
        }
        held_ = true;
        if (!reported_ && CollectionCount && frame.now - startedAt_ > kReportAfter) {
            reported_ = true;
            LOGI("gc_smooth: %d clean-ups in %.0f minutes", CollectionCount(0) - collections_, kReportAfter / 60);
        }
    }

    void Reset() override {
        if (held_ && SliceNs() == written_) SetSliceNs(base_);
        held_ = false;
        lastNumber_ = 0;
        frameMs_ = 0;
    }

private:
    uint64_t base_ = 0, written_ = 0, lastNumber_ = 0;
    double lastNow_ = 0, startedAt_ = 0;
    float frameMs_ = 0;
    int32_t collections_ = 0;
    bool held_ = false, reported_ = false;
};
SC_FEATURE(GcSmooth);

}  // namespace
}  // namespace sc
