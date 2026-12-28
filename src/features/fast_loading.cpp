// A world loads as fast as the computer can, not as fast as a menu allows.
//
// The engine reads a scene on other threads, but what was read becomes objects
// on the main thread, and there it may take only a slice of every frame: 4 ms
// (Application.backgroundLoadingPriority, BelowNormal; the game never changes
// it before a world). The game draws the loading screen with 30 frames a second
// like all of its menus, so of every second 120 ms were spent on loading. Two
// limits more: textures and meshes go to the graphics card for 2 ms of a frame
// (asyncUploadTimeSlice), out of a buffer of 16 MB.
//
// While a world loads the slices become 50 and 20 ms, the buffer 96 MB, and the
// frame rate is one at which no short step waits for the next frame. Nobody
// plays then, so nobody misses the frames. Everything goes back when the world
// is seen.
//
// None of this makes a disk faster. Measured on a hard disk with files that were
// in no memory: 129 s as the game does it and 136 s with this feature alone,
// which is no difference between two runs. The slices can only count where the
// files come quickly: from an SSD, or out of memory because of read_ahead.cpp.
// loading.cpp logs how long the main thread worked.
#include "feature.h"

#include "loading.h"

namespace sc {
namespace {

SC_BINDINGS("fast_loading");
SC_CLASS(Application, "UnityEngine", "Application");
SC_METHOD(SetPriority, Application, "static System.Void set_backgroundLoadingPriority(UnityEngine.ThreadPriority)",
          void(int32_t));
SC_CLASS(QualitySettings, "UnityEngine", "QualitySettings");
SC_METHOD(VSync, QualitySettings, "static System.Int32 get_vSyncCount()", int32_t());
SC_METHOD(SetVSync, QualitySettings, "static System.Void set_vSyncCount(System.Int32)", void(int32_t));
SC_CLASS(FpsLimiter, "Sons", "FpsLimiter");
SC_FIELD(LockedFps, FpsLimiter, "static System.Int32 _lockedTargetFps", int32_t);  // -1: not locked
SC_ENUM(kHigh, "UnityEngine.ThreadPriority.High", 4);
// The game never asks for these, so the build has only the engine's side.
SC_ENGINE_ICALL(Priority, "static UnityEngine.ThreadPriority UnityEngine.Application::get_backgroundLoadingPriority()",
                int32_t());
SC_ENGINE_ICALL(UploadMs, "static System.Int32 UnityEngine.QualitySettings::get_asyncUploadTimeSlice()", int32_t());
SC_ENGINE_ICALL(SetUploadMs, "static System.Void UnityEngine.QualitySettings::set_asyncUploadTimeSlice(System.Int32)",
                void(int32_t));
SC_ENGINE_ICALL(UploadMb, "static System.Int32 UnityEngine.QualitySettings::get_asyncUploadBufferSize()", int32_t());
SC_ENGINE_ICALL(SetUploadMb, "static System.Void UnityEngine.QualitySettings::set_asyncUploadBufferSize(System.Int32)",
                void(int32_t));

constexpr int32_t kFrames = 60;      // a second; the loading screen has nothing to show for more
constexpr int32_t kUploadMs = 20;    // of a frame that takes 50 ms anyway
constexpr int32_t kUploadMb = 96;    // the largest single picture has 64 MB

class FastLoading final : public Feature {
public:
    FastLoading()
        : Feature({.id = "fast_loading",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Faster loading", "Быстрая загрузка"},
                   .help = {"What is read becomes the world at once and not in small slices of every frame. Meant for an "
                            "SSD, or for a hard disk together with \"Read the world in the menu\". A hard disk alone "
                            "gains nothing",
                            "Прочитанное сразу становится миром, а не малыми долями каждого кадра. Для SSD или для "
                            "жёсткого диска вместе с «Читать мир ещё в меню». Одному жёсткому диску это ничего не даёт"},
                   .inMenu = true,
                   .bindings = &sc_bindings}) {}

    void Tick(const Frame&) override {
        if (loading::Now() != loading::What::kWorld) {
            if (at_) Restore();
            return;
        }
        const int32_t was[] = {Priority(), VSync(), UploadMs(), UploadMb()};
        priority_.Update(was[0], [](int32_t v) { return std::max(v, kHigh); }, [](int32_t v) { SetPriority(v); });
        vsync_.Update(was[1], [](int32_t) { return 0; }, [](int32_t v) { SetVSync(v); });
        uploadMs_.Update(was[2], [](int32_t v) { return std::max(v, kUploadMs); }, [](int32_t v) { SetUploadMs(v); });
        uploadMb_.Update(was[3], [](int32_t v) { return std::max(v, kUploadMb); }, [](int32_t v) { SetUploadMb(v); });
        // Locked by somebody else: theirs, unless it is lower.
        fps_.Update(LockedFps.Get(), [](int32_t v) { return std::max(v, kFrames); }, [](int32_t v) { LockedFps.Set(v); });
        if (at_) return;
        at_ = true;
        LOGI("fast_loading: priority %d instead of %d, upload %d ms and %d MB instead of %d and %d, vertical sync 0 "
             "instead of %d, %d frames a second", kHigh, was[0], kUploadMs, kUploadMb, was[2], was[3], was[1], kFrames);
        loading::Note("fast_loading");
    }

    void Reset() override {
        if (at_) Restore();
    }

private:
    void Restore() {
        at_ = false;
        priority_.Restore(Priority(), [](int32_t v) { SetPriority(v); });
        vsync_.Restore(VSync(), [](int32_t v) { SetVSync(v); });
        uploadMs_.Restore(UploadMs(), [](int32_t v) { SetUploadMs(v); });
        uploadMb_.Restore(UploadMb(), [](int32_t v) { SetUploadMb(v); });
        fps_.Restore(LockedFps.Get(), [](int32_t v) { LockedFps.Set(v); });
    }

    Borrowed<int32_t> priority_, vsync_, uploadMs_, uploadMb_, fps_;
    bool at_ = false;
};
SC_FEATURE(FastLoading);

}  // namespace
}  // namespace sc
