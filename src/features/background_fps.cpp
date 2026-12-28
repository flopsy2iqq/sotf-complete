// While another window is in front the game draws 30 frames a second.
//
// It uses the game's own limiter, which already does this in the menus: a
// locked rate in FpsLimiter, which no part of the game sets. Not for the host
// of a game: the others depend on how often it computes the world. And not before
// a world is loaded: until then fast_loading has the lock, for more frames.
#include "feature.h"
#include "loading.h"

#include <algorithm>

namespace sc {
namespace {

SC_BINDINGS("background_fps");
SC_CLASS(Application, "UnityEngine", "Application");
SC_METHOD(IsFocused, Application, "static System.Boolean get_isFocused()", bool());
SC_CLASS(FpsLimiter, "Sons", "FpsLimiter");
SC_FIELD(LockedFps, FpsLimiter, "static System.Int32 _lockedTargetFps", int32_t);  // -1: not locked

constexpr double kAfterSeconds = 3;

class BackgroundFps final : public Feature {
public:
    BackgroundFps()
        : Feature({.id = "background_fps",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Slower in the background", "Медленнее в фоне"},
                   .help = {"While another window is in front the game draws fewer frames, so that the computer is "
                            "quiet and free for other things. Not while you host a game for others",
                            "Пока впереди другое окно, игра рисует меньше кадров: компьютер тише и свободен для "
                            "других дел. Не действует, когда вы хост игры"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings}) {}

    Option<int> fps{this, "fps", 30, 10, 120, {"Frames per second", "Кадров в секунду"}, 5};

    void Tick(const Frame& frame) override {
        const bool loads = frame.unseen || loading::Now() == loading::What::kWorld;
        if (loads || IsFocused() || frame.role == Role::kServer) {
            awaySince_ = -1;
            locked_.Restore(LockedFps.Get(), [](int32_t v) { LockedFps.Set(v); });
            return;
        }
        if (awaySince_ < 0) awaySince_ = frame.now;
        if (frame.now - awaySince_ < kAfterSeconds) return;
        locked_.Update(
            LockedFps.Get(), [&](int32_t game) { return game > 0 ? std::min<int32_t>(game, fps) : static_cast<int32_t>(fps); },
            [](int32_t v) { LockedFps.Set(v); });
        if (!told_) {
            told_ = true;
            LOGI("background_fps: the window is in the background, %d frames a second", static_cast<int>(fps));
        }
    }

    void Reset() override {
        if (locked_.Held()) locked_.Restore(LockedFps.Get(), [](int32_t v) { LockedFps.Set(v); });
        awaySince_ = -1;
    }

private:
    Borrowed<int32_t> locked_;
    double awaySince_ = -1;
    bool told_ = false;
};
SC_FEATURE(BackgroundFps);

}  // namespace
}  // namespace sc
