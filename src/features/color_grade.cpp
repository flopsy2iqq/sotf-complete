// Colours that follow the hour and the weather.
//
// The game's default grade is one for the whole day: flat (contrast -30) and a
// little pale (saturation -5). This adds small steps on top of it: warm light
// and more contrast while the sun is low, clear colours by day, cool shadows at
// night, paler colours in the rain. The steps are relative to the grade's own
// values and small enough to look like light and not like a filter.
//
// Only with the grade "Default". Whoever picked another one in the menu wanted
// that look, and gets it unchanged. Caves and bunkers keep theirs as well.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("color_grade");
SC_CLASS(Colors, "UnityEngine.Rendering.HighDefinition", "ColorAdjustments");
SC_FIELD(Contrast, Colors, "UnityEngine.Rendering.ClampedFloatParameter contrast", Obj*);
SC_FIELD(Saturation, Colors, "UnityEngine.Rendering.ClampedFloatParameter saturation", Obj*);
SC_CLASS(Split, "UnityEngine.Rendering.HighDefinition", "SplitToning");
SC_FIELD(SplitShadows, Split, "UnityEngine.Rendering.ColorParameter shadows", Obj*);
SC_FIELD(SplitHighlights, Split, "UnityEngine.Rendering.ColorParameter highlights", Obj*);

// What is added to the grade. The tints are distances from grey: grey does
// nothing in a split toning.
struct Mood {
    float contrast, saturation;
    Vec3 shadows, highlights;
};
constexpr Mood kDay{6, 5, {-0.006f, 0, 0.012f}, {0.010f, 0.004f, -0.008f}};
constexpr Mood kLowSun{10, 9, {-0.012f, -0.002f, 0.022f}, {0.045f, 0.008f, -0.045f}};
constexpr Mood kNight{4, -2, {-0.012f, 0, 0.022f}, {-0.004f, 0, 0.008f}};
constexpr Mood kRain{2, -6, {-0.006f, 0, 0.010f}, {-0.006f, 0.001f, 0.006f}};

Mood Mix(const Mood& a, const Mood& b, float t) {
    return {Lerp(a.contrast, b.contrast, t), Lerp(a.saturation, b.saturation, t), Lerp(a.shadows, b.shadows, t),
            Lerp(a.highlights, b.highlights, t)};
}

class ColorGrade final : public Feature {
public:
    ColorGrade()
        : Feature({.id = "color_grade",
                   .section = "light",
                   .title = {"Colours of the hour", "Цвета времени суток"},
                   .help = {"Warmer light while the sun is low, clearer colours by day, cooler nights. Only with the "
                            "game's default colour grade.",
                            "Теплее свет низкого солнца, чище краски днём, холоднее ночи. Только при стандартной "
                            "цветокоррекции игры."},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> strength{this, "strength", 1, 0, 2, {"Strength", "Сила"}, 0.1f};

    void Tick(const Frame& frame) override {
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + 1;
            Look();
        }
        const bool wanted = default_ && frame.inOutsideWorld && !frame.inCave;
        weight_ = MoveTowards(weight_, wanted ? 1.0f : 0.0f, frame.dt / 1.5f);
        if (weight_ <= 0) {
            volume_.SetWeight(0);
            return;
        }
        if (!volume_ && (frame.now < retry_ || !Start(frame))) return;

        const Mood target = MoodOf(frame);
        mood_ = started_ ? Mix(mood_, target, 1 - Glide(1, 0, 15, frame.dt)) : target;
        started_ = true;
        const auto tint = [&](Vec3 v) {
            return Color{0.5f + v.x * strength, 0.5f + v.y * strength, 0.5f + v.z * strength, 1};
        };
        Obj* colors = colors_.Get();
        Obj* split = split_.Get();
        hdrp::Override(Contrast.Get(colors), std::clamp(contrast_ + mood_.contrast * strength, -100.0f, 100.0f));
        hdrp::Override(Saturation.Get(colors), std::clamp(saturation_ + mood_.saturation * strength, -100.0f, 100.0f));
        hdrp::Override(SplitShadows.Get(split), tint(mood_.shadows));
        hdrp::Override(SplitHighlights.Get(split), tint(mood_.highlights));
        volume_.SetWeight(SmoothStep(weight_));
    }

    void Reset() override {
        volume_.Destroy();
        colors_.Reset();
        split_.Reset();
        weight_ = 0;
        lookAt_ = retry_ = 0;
        started_ = false;
    }

private:
    static Mood MoodOf(const Frame& frame) {
        Mood mood = kNight;
        if (!frame.night) {
            // 0 at the horizon, 1 from 25 degrees up.
            const float high = SmoothStep(InverseLerp(4, 25, light::LightElevation()));
            mood = Mix(kLowSun, kDay, high);
        }
        if (frame.rain != Rain::kNone || frame.snowing) mood = Mix(mood, kRain, frame.rain == Rain::kLight ? 0.5f : 0.9f);
        return mood;
    }

    // Which grade the player has, and its own values.
    void Look() {
        Obj* grade = light::DefaultGrade() ? light::GradeVolume() : nullptr;
        default_ = grade != nullptr;
        if (!grade) {
            if (!toldOther_) LOGI("color_grade: the game's colour grade is not \"Default\"; nothing changes with it");
            toldOther_ = true;
            return;
        }
        contrast_ = saturation_ = 0;
        Obj* colors = light::ActiveComponent(grade, Colors);
        if (hdrp::Overridden(Contrast.Get(colors))) contrast_ = hdrp::Value<float>(Contrast.Get(colors));
        if (hdrp::Overridden(Saturation.Get(colors))) saturation_ = hdrp::Value<float>(Saturation.Get(colors));
    }

    bool Start(const Frame& frame) {
        retry_ = frame.now + 5;
        if (!volume_.Create("sotf-complete colours", 0.5f, frame.camera)) return false;
        colors_.Set(volume_.Add(Colors));
        split_.Set(volume_.Add(Split));
        if (!told_) {
            told_ = true;
            LOGI("color_grade: on top of the game's grade with contrast %.0f and saturation %.0f", contrast_, saturation_);
        }
        return true;
    }

    hdrp::OwnVolume volume_;
    ManagedRef colors_, split_;
    bool default_ = false, started_ = false, told_ = false, toldOther_ = false;
    float contrast_ = 0, saturation_ = 0, weight_ = 0;
    double lookAt_ = 0, retry_ = 0;
    Mood mood_{};
};
SC_FEATURE(ColorGrade);

}  // namespace
}  // namespace sc
