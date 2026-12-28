// Corners, roots and the ground under bushes get their depth back.
//
// Where little of the sky reaches, less light arrives: the pipeline works that out
// from the depth of the picture (ambient occlusion). The game has it, but small:
// with the menu's HIGH it looks 0.8 m far, at most 35 pixels of a half-size
// picture, so close to the eye it is a thin line and between trees there is none.
// This takes the game's own effect, makes it twice as strong, lets it
// see as far as things are large, and lets it touch the light of the sun, too.
//
// In the sun the shadow map draws trees and rocks, but not blades of grass, stones
// and bark. For those the pipeline looks along a short ray in the depth of the
// picture (contact shadows): 25 cm close to the eye, and here twice as far.
//
// Only by day and at dusk. It makes dark places darker, and at night everything is
// a dark place: a night looks exactly as the game makes it. Caves have settings of
// their own. Nothing here writes to the depth buffer or to the motion vectors.
#include <algorithm>

#include "feature.h"
#include "hdrp.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("deep_corners");
SC_CLASS(Occlusion, "UnityEngine.Rendering.HighDefinition", "ScreenSpaceAmbientOcclusion");
SC_CLASS(WithQuality, "UnityEngine.Rendering.HighDefinition", "VolumeComponentWithQuality");
SC_FIELD(Quality, WithQuality, "UnityEngine.Rendering.HighDefinition.ScalableSettingLevelParameter quality", Obj*);
SC_FIELD(Intensity, Occlusion, "UnityEngine.Rendering.ClampedFloatParameter intensity", Obj*);
SC_FIELD(OnDirect, Occlusion, "UnityEngine.Rendering.ClampedFloatParameter directLightingStrength", Obj*);
SC_FIELD(Radius, Occlusion, "UnityEngine.Rendering.ClampedFloatParameter radius", Obj*);
SC_FIELD(Steps, Occlusion, "UnityEngine.Rendering.ClampedIntParameter m_StepCount", Obj*);
SC_FIELD(FullSize, Occlusion, "UnityEngine.Rendering.BoolParameter m_FullResolution", Obj*);
SC_FIELD(MostPixels, Occlusion, "UnityEngine.Rendering.ClampedIntParameter m_MaximumRadiusInPixels", Obj*);
SC_CLASS(Contact, "UnityEngine.Rendering.HighDefinition", "ContactShadows");
SC_FIELD(RayLength, Contact, "UnityEngine.Rendering.ClampedFloatParameter length", Obj*);
SC_FIELD(Thickness, Contact, "UnityEngine.Rendering.ClampedFloatParameter thicknessScale", Obj*);
SC_FIELD(RaySteps, Contact, "UnityEngine.Rendering.NoInterpClampedIntParameter m_SampleCount", Obj*);

constexpr float kPriority = -0.5f;  // above dusk and night, below caves and the menu's grade
constexpr int32_t kOwnQuality = 3;  // not a level of the pipeline's settings: the numbers below count

class DeepCorners final : public Feature {
public:
    DeepCorners()
        : Feature({.id = "deep_corners",
                   .section = "light",
                   .from = Tier::kHigh,
                   .title = {"Deep corners", "Глубокие углы"},
                   .help = {"By day it gets darker between roots, under bushes and in the corners of rooms, and every "
                            "stone and blade of grass has its shadow, so the forest floor and houses look less flat. "
                            "Needs ambient occlusion in the graphics menu.",
                            "Днём между корнями, под кустами и в углах комнат темнее, а у каждого камня и травинки есть "
                            "тень: лес и дома выглядят объёмнее. Нужно затенение (Ambient Occlusion) в меню графики."},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready, light::LookReady}}) {}

    Option<float> strength{this, "strength", 1, 0.2f, 2, {"Strength", "Сила"}, 0.1f};
    Option<float> reach{this, "reach_m", {1.6f, 1.6f, 2, 2.4f}, 0.8f, 4,
                        {"How far it reaches, metres", "Как далеко достаёт, метров"}, 0.1f};
    Option<bool> full{this, "full_size", false,
                      {"Finer, for about 1 ms of the graphics card", "Тоньше, ценой около 1 мс видеокарты"}};

    void Tick(const Frame& frame) override {
        if (frame.now >= askAt_) {
            askAt_ = frame.now + 1;
            look_.Update(frame.now);
            games_ = look_.Below(kPriority, Occlusion, Intensity, 0.0f);
            radius_ = look_.Below(kPriority, Occlusion, Radius, 2.0f);
            direct_ = look_.Below(kPriority, Occlusion, OnDirect, 0.0f);
            length_ = look_.Below(kPriority, Contact, RayLength, 0.15f);
            thick_ = look_.Below(kPriority, Contact, Thickness, 0.15f);
            day_ = frame.night ? 0 : SmoothStep(InverseLerp(-1, 8, light::LightElevation()));
            write_ = true;
            // Whoever sets it to LOW, where it is 25 cm small, wants the time back.
            usable_ = games_ > 0 && radius_ > 0.3f;
            if (!usable_ && !toldNone_) {
                toldNone_ = true;
                LOGI("deep_corners: ambient occlusion is off or on LOW in the graphics menu, so it stays as it is");
            }
        }
        const float wanted = usable_ && frame.inOutsideWorld && !frame.inCave ? day_ : 0;
        weight_ = MoveTowards(weight_, wanted, frame.dt / 3);
        if (weight_ <= 0) {
            volume_.SetWeight(0);
            return;
        }
        if (!volume_) {
            if (frame.now < retry_) return;
            retry_ = frame.now + 5;
            if (!Create(frame)) return;
        }
        if (write_) Write(frame);
        volume_.SetWeight(weight_);
    }

    void Reset() override {
        volume_.Destroy();
        component_.Reset(), contact_.Reset();
        look_.Reset();
        weight_ = 0;
        askAt_ = retry_ = 0;
        usable_ = false;
    }

private:
    bool Create(const Frame& frame) {
        if (!volume_.Create("sotf-complete corners", kPriority, frame.camera)) return false;
        Obj* c = volume_.Add(Occlusion);
        Obj* contact = volume_.Add(Contact);
        if (!c || !contact) {
            volume_.Destroy();
            return false;
        }
        component_.Set(c), contact_.Set(contact);
        write_ = true;
        if (!told_) {
            told_ = true;
            LOGI("deep_corners: occlusion of %.1f over %.1f m instead of %.1f over %.1f m, small shadows of %.2f m "
                 "instead of %.2f", Stronger(), Reach(), games_, radius_, Longer(), length_);
        }
        return true;
    }
    float Stronger() const { return std::min(games_ * (1 + strength), 4.0f); }
    float Longer() const { return std::min(length_ * (1 + strength), 1.0f); }
    float Reach() const { return std::clamp(std::max(static_cast<float>(reach), radius_), 0.25f, 5.0f); }

    void Write(const Frame& frame) {
        write_ = false;
        Obj* c = component_.Get();
        hdrp::Override(Quality.Get(c), kOwnQuality);
        hdrp::Override(Intensity.Get(c), Stronger());
        hdrp::Override(OnDirect.Get(c), std::min(direct_ + 0.3f * strength, 0.85f));
        hdrp::Override(Radius.Get(c), Reach());
        hdrp::Override(Steps.Get(c), ByTier<int32_t>(frame.tier, 6, 6, 10, 14));
        hdrp::Override(MostPixels.Get(c), ByTier<int32_t>(frame.tier, 64, 64, 128, 200));
        hdrp::Override(FullSize.Get(c), static_cast<bool>(full));
        Obj* s = contact_.Get();
        hdrp::Override(Quality.Get(s), kOwnQuality);
        hdrp::Override(RayLength.Get(s), Longer());
        // A longer ray passes behind more things; what it misses leaves a gap of light.
        hdrp::Override(Thickness.Get(s), std::max(thick_, 0.15f));
        hdrp::Override(RaySteps.Get(s), ByTier<int32_t>(frame.tier, 8, 8, 12, 20));
    }

    hdrp::OwnVolume volume_;
    light::GameLook look_;
    ManagedRef component_, contact_;
    float games_ = 0, radius_ = 1, direct_ = 0, day_ = 0, weight_ = 0;
    float length_ = 0, thick_ = 0;
    bool usable_ = false, write_ = true;
    double askAt_ = 0, retry_ = 0;
    bool told_ = false, toldNone_ = false;
};
SC_FEATURE(DeepCorners);

}  // namespace
}  // namespace sc
