// A closer look while a key is held.
//
// The game has one place that says how wide the player's view is: aiming with a
// scope, the binoculars and the cutscenes all register there, and whoever came
// last has it. The zoom is one more of them. It never takes the view from
// another: it waits until nobody has it, and lets go when somebody comes.
//
// The mouse turns the view slower by as much as things look larger, so the same
// movement of the hand crosses the same part of the screen.
#include <cmath>

#include "feature.h"
#include "handy_keys.h"

namespace sc {
namespace {

SC_BINDINGS("zoom");
SC_CLASS(View, "Sons.FieldOfView", "FovManager");
SC_FIELD(DefaultFov, View, "System.Single _defaultFov", float);
SC_FIELD(GlobalOffset, View, "static System.Int32 _globalOffset", int32_t);  // the player's own setting
SC_FIELD(ActiveSource, View, "UnityEngine.Object _activeSource", Obj*);
SC_METHOD(Register, View,
          "System.Boolean RegisterAbsolute(UnityEngine.Object, System.Single, System.Single, UnityEngine.AnimationCurve)",
          bool(Obj*, Obj*, float, float, Obj*));
SC_METHOD(Unregister, View,
          "System.Void Unregister(UnityEngine.Object, System.Single, UnityEngine.AnimationCurve)",
          void(Obj*, Obj*, float, Obj*));
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(HeadRotator, LocalPlayer, "static SimpleMouseRotator <CamRotator>k__BackingField", Obj*);
SC_FIELD(BodyRotator, LocalPlayer, "static SimpleMouseRotator <MainRotator>k__BackingField", Obj*);
SC_CLASS(Rotator, "", "SimpleMouseRotator");
SC_FIELD(TurnSpeed, Rotator, "System.Single rotationSpeed", float);

// No speed: then the game moves the view by 1000 degrees per second, and so
// keeps up with the zoom. It multiplies a speed by the time of a frame twice.
constexpr float kAtOnce = 0;
constexpr float kIn = 0.18f, kOut = 0.14f;  // seconds
constexpr float kHalf = 3.14159265f / 360;  // a half of an angle in degrees, in radians

// The angle at which things look `times` larger than at `fov`.
float Closer(float fov, float times) { return std::atan(std::tan(fov * kHalf) / times) / kHalf; }

// How fast the mouse turns one of the two things it turns.
class Turning {
public:
    void Slow(Obj* rotator, float factor) {
        if (rotator_.Get() != rotator) {
            Restore();
            rotator_.Set(rotator);
        }
        if (!unity::Alive(rotator)) return;
        speed_.Update(TurnSpeed.Get(rotator), [&](float base) { return base * factor; },
                      [&](float v) { TurnSpeed.Set(rotator, v); });
    }
    void Restore() {
        Obj* rotator = rotator_.Get();
        if (unity::Alive(rotator))
            speed_.Restore(TurnSpeed.Get(rotator), [&](float v) { TurnSpeed.Set(rotator, v); });
        speed_.Forget();
        rotator_.Reset();
    }

private:
    ManagedRef rotator_;
    Borrowed<float> speed_;
};

class Zoom final : public Feature {
public:
    Zoom()
        : Feature({.id = "zoom",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .title = {"A closer look", "Приблизить взгляд"},
                   .help = {"Hold the key to look closer at what is far away; the mouse turns slower to match. Nothing "
                            "happens while you aim or look through the binoculars",
                            "Зажмите клавишу, чтобы рассмотреть то, что далеко; мышь при этом поворачивает медленнее. "
                            "Пока вы целитесь или смотрите в бинокль, ничего не меняется"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    Choice key{this, "key", handy::FreeKey("F"), handy::FreeKeys(), {"The key to hold", "Какую клавишу держать"}};
    Option<float> times{this, "times", 2, 1.3f, 3, {"How many times closer", "Во сколько раз ближе"}, 0.1f};

    void Tick(const Frame& frame) override {
        key_.Read(key);
        if (level_ <= 0 && !key_.Held()) return;
        Obj* view = ViewOf(frame);
        if (!view) return;
        Obj* other = ActiveSource.Get(view);
        if (unity::Alive(other) && other != source_.Get()) {  // aiming, binoculars, a cutscene
            level_ = 0;
            Mouse(1);
            return;
        }
        const bool wanted = key_.Held() && handy::PlayerActs(frame);
        if (level_ <= 0 && !wanted) return;
        level_ = MoveTowards(level_, wanted ? 1.0f : 0.0f, frame.dt / (wanted ? kIn : kOut));
        if (level_ <= 0) {
            LetGo(view);
            return;
        }
        if (!source_ && !source_.Create("sotf-complete zoom")) return;
        const auto offset = static_cast<float>(GlobalOffset.Get());
        const float usual = DefaultFov.Get(view) + offset;
        if (usual <= 1 || usual >= 179) return;  // the game has not measured its camera yet
        const float closer = std::pow(static_cast<float>(times), SmoothStep(level_));
        Register(view, source_.Get(), Closer(usual, closer) - offset, kAtOnce, nullptr);
        Mouse(1 / closer);
        if (!said_) {
            said_ = true;
            LOGI("zoom: from %.0f to %.0f degrees", usual, Closer(usual, times));
        }
    }

    void Reset() override {
        if (Obj* view = unity::OrNull(view_.Get()); view && source_) LetGo(view);
        Mouse(1);
        source_.Destroy();
        view_.Reset();
        camera_ = nullptr;
        key_.Forget();
        level_ = 0;
        said_ = false;
    }

private:
    Obj* ViewOf(const Frame& frame) {
        if (!frame.camera) return nullptr;
        if (camera_ != frame.camera || !unity::Alive(view_.Get())) {
            if (camera_ == frame.camera && frame.now < look_) return nullptr;
            look_ = frame.now + 2;
            camera_ = frame.camera;
            // The game's own way to it, for the binoculars, is down from the player.
            Obj* view = unity::GetComponentInParent(frame.camera, View);
            view_.Set(view ? view : unity::GetComponentInChildren(frame.player, View, true));
            if (!view_.Get()) LOG_LIMITED(Warn, 1, "zoom: the camera has no view to change");
        }
        return unity::OrNull(view_.Get());
    }

    // The view is back at its usual width by now, so nothing jumps.
    void LetGo(Obj* view) {
        if (ActiveSource.Get(view) == source_.Get()) Unregister(view, source_.Get(), kAtOnce, nullptr);
        Mouse(1);
    }

    void Mouse(float factor) {
        if (factor >= 1) {
            head_.Restore();
            body_.Restore();
        } else {
            head_.Slow(unity::OrNull(HeadRotator.Get()), factor);
            body_.Slow(unity::OrNull(BodyRotator.Get()), factor);
        }
    }

    handy::Hotkey key_;
    unity::OwnObject source_;  // who the game thinks has the view
    ManagedRef view_;
    Obj* camera_ = nullptr;  // only compared
    double look_ = 0;
    Turning head_, body_;
    float level_ = 0;
    bool said_ = false;
};
SC_FEATURE(Zoom);

}  // namespace
}  // namespace sc
