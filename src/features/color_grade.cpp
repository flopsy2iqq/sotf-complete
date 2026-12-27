// Colours that follow the hour and the weather.
//
// The game has one look for the whole day. This adds small steps on top of it:
// clear colours by day, warm light while the sun is low, softer contrast and cool
// shadows at night, paler colours in the rain, and a little light in the deepest
// shade, which the game darkens by 40 %. The steps are added to the values the game's
// volumes give at this hour, and small enough to look like light and not like a
// filter.
//
// A colour grade of the menu keeps its character: contrast moves half as far, a
// grade without colours stays without, and one that bends colours by curves or
// has a split toning of its own gets no tint. Caves and bunkers stay as they are.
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
SC_CLASS(Tones, "UnityEngine.Rendering.HighDefinition", "ShadowsMidtonesHighlights");
SC_FIELD(ToneShadows, Tones, "UnityEngine.Rendering.Vector4Parameter shadows", Obj*);
SC_CLASS(Curves, "UnityEngine.Rendering.HighDefinition", "ColorCurves");

constexpr float kPriority = 0.5f;  // above the grades (0), below low health (1)

// What is added to the game's look. shade lights up what is nearly black, as a
// share of the brightness there; more contrast takes about as much away by day.
// The tints are distances from grey: grey does nothing in a split toning.
struct Mood {
    float contrast, saturation, shade;
    Vec3 shadows, highlights;
};
constexpr Mood kDay{8, 7, 0.08f, {-0.006f, 0, 0.012f}, {0.010f, 0.004f, -0.008f}};
constexpr Mood kLowSun{6, 9, 0.16f, {-0.012f, -0.002f, 0.022f}, {0.045f, 0.008f, -0.045f}};
constexpr Mood kNight{-6, 0, 0.12f, {-0.012f, 0, 0.022f}, {-0.004f, 0, 0.008f}};
constexpr Mood kRain{2, -4, 0.08f, {-0.006f, 0, 0.010f}, {-0.006f, 0.001f, 0.006f}};

Mood Mix(const Mood& a, const Mood& b, float t) {
    return {Lerp(a.contrast, b.contrast, t), Lerp(a.saturation, b.saturation, t), Lerp(a.shade, b.shade, t),
            Lerp(a.shadows, b.shadows, t), Lerp(a.highlights, b.highlights, t)};
}

class ColorGrade final : public Feature {
public:
    ColorGrade()
        : Feature({.id = "color_grade",
                   .section = "light",
                   .title = {"Colours of the hour", "Цвета времени суток"},
                   .help = {"Clearer colours by day, warmer light while the sun is low, cooler nights, and shade you can "
                            "see into. Works on top of the colour grade from the game's menu.",
                            "Чище краски днём, теплее свет низкого солнца, холоднее ночи, а в тени что-то видно. "
                            "Работает поверх цветокоррекции из меню игры."},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> strength{this, "strength", 1, 0, 2, {"Strength", "Сила"}, 0.1f};

    void Tick(const Frame& frame) override {
        const bool wanted = frame.inOutsideWorld && !frame.inCave;
        weight_ = MoveTowards(weight_, wanted ? 1.0f : 0.0f, frame.dt / 1.5f);
        if (weight_ <= 0) {
            volume_.SetWeight(0);
            return;
        }
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + 0.5;
            Look(frame);
        }
        if (!volume_ && (frame.now < retry_ || !Start(frame))) return;

        const Mood target = MoodOf(frame);
        mood_ = started_ && !leap_.Happened(frame) ? Mix(mood_, target, 1 - Glide(1, 0, 15, frame.dt)) : target;
        started_ = true;
        const auto tint = [&](Vec3 v) {
            const float s = strength * tint_;
            return Color{0.5f + v.x * s, 0.5f + v.y * s, 0.5f + v.z * s, 1};
        };
        Obj* colors = colors_.Get();
        Obj* split = split_.Get();
        hdrp::Override(Contrast.Get(colors), std::clamp(contrast_ + mood_.contrast * share_ * strength, -100.0f, 100.0f));
        hdrp::Override(Saturation.Get(colors),
                       std::clamp(saturation_ + mood_.saturation * colour_ * strength, -100.0f, 100.0f));
        if (tint_ > 0) {
            hdrp::Override(SplitShadows.Get(split), tint(mood_.shadows));
            hdrp::Override(SplitHighlights.Get(split), tint(mood_.highlights));
        } else {
            hdrp::ClearOverride(SplitShadows.Get(split));
            hdrp::ClearOverride(SplitHighlights.Get(split));
        }
        // Below 0 the fourth number is a share: -0.4 leaves 60 % of the light.
        // What the game does not darken needs no help.
        Vec4 shade = shade_;
        if (shade.w < 0) shade.w = std::min(shade.w + mood_.shade * share_ * strength * (1 + shade.w), 0.0f);
        hdrp::Override(ToneShadows.Get(tones_.Get()), shade);
        volume_.SetWeight(SmoothStep(weight_));
    }

    void Reset() override {
        volume_.Destroy();
        colors_.Reset();
        split_.Reset();
        tones_.Reset();
        look_.Reset();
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

    // What the game itself shows at this hour, and how much of a change the grade
    // of the menu can take.
    void Look(const Frame& frame) {
        look_.Update(frame.now);
        contrast_ = look_.Below(kPriority, Colors, Contrast, 0.0f);
        saturation_ = look_.Below(kPriority, Colors, Saturation, 0.0f);
        shade_ = look_.Below(kPriority, Tones, ToneShadows, Vec4{1, 1, 1, 0});
        Obj* grade = light::GradeVolume();
        share_ = grade ? 0.5f : 1.0f;
        const bool bent = grade && (light::ActiveComponent(grade, Curves) || light::ActiveComponent(grade, Split));
        // A picture without colours must not get any.
        colour_ = bent ? 0 : share_ * Clamp01((saturation_ + 100) / 60);
        tint_ = colour_;
    }

    bool Start(const Frame& frame) {
        retry_ = frame.now + 5;
        if (!volume_.Create("sotf-complete colours", kPriority, frame.camera)) return false;
        colors_.Set(volume_.Add(Colors));
        split_.Set(volume_.Add(Split));
        tones_.Set(volume_.Add(Tones));
        if (!told_) {
            told_ = true;
            LOGI("color_grade: on top of the game's contrast %.0f, saturation %.0f and shade %.2f%s", contrast_, saturation_,
                 shade_.w, share_ < 1 ? ", half as much because of the menu's colour grade" : "");
        }
        return true;
    }

    hdrp::OwnVolume volume_;
    light::GameLook look_;
    light::Leap leap_;
    ManagedRef colors_, split_, tones_;
    bool started_ = false, told_ = false;
    float contrast_ = 0, saturation_ = 0, weight_ = 0;  // the game's, and how much of the mod's applies
    Vec4 shade_{1, 1, 1, 0};
    float share_ = 1, colour_ = 1, tint_ = 1;
    double lookAt_ = 0, retry_ = 0;
    Mood mood_{};
};
SC_FEATURE(ColorGrade);

}  // namespace
}  // namespace sc
