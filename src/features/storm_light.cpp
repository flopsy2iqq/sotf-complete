// The light goes when a storm comes.
//
// The game's weather has a storm factor that thickens the clouds before the
// first drop falls. The light on the ground hardly follows: the sun keeps
// its strength between the clouds, and the exposure evens out the rest. This
// feature takes the same factor, so it starts when the clouds do: less direct
// sun, a slightly darker exposure, a cooler and paler picture.
//
// Only by day. Nights are dark enough in the rain.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("storm_light");
SC_CLASS(CloudManager, "Sons.Atmosphere", "CloudManager");
SC_FIELD(CloudInstance, CloudManager, "static Sons.Atmosphere.CloudManager _instance", Obj*);
SC_FIELD(CloudSun, CloudManager, "UnityEngine.Light _sunLight", Obj*);
SC_FIELD(StormFactor, CloudManager, "System.Single _currentCloudStormFactor", float);
SC_CLASS(Exposure, "UnityEngine.Rendering.HighDefinition", "Exposure");
SC_FIELD(Compensation, Exposure, "UnityEngine.Rendering.FloatParameter compensation", Obj*);
SC_CLASS(WhiteBalance, "UnityEngine.Rendering.HighDefinition", "WhiteBalance");
SC_FIELD(Temperature, WhiteBalance, "UnityEngine.Rendering.ClampedFloatParameter temperature", Obj*);
SC_CLASS(Colors, "UnityEngine.Rendering.HighDefinition", "ColorAdjustments");
SC_FIELD(Saturation, Colors, "UnityEngine.Rendering.ClampedFloatParameter saturation", Obj*);

class StormLight final : public Feature {
public:
    StormLight()
        : Feature({.id = "storm_light",
                   .section = "light",
                   .title = {"Storm light", "Свет перед бурей"},
                   .help = {"Before and during a storm the day gets darker and cooler.",
                            "Перед бурей и во время неё день становится темнее и холоднее."},
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady},
                   .yields = {compat::kRealWeather}}) {}

    Option<float> strength{this, "strength", 1, 0, 1.5f, {"Strength", "Сила"}, 0.1f};

    void Tick(const Frame& frame) override {
        Obj* clouds = unity::OrNull(CloudInstance.Get());
        // The game sets 0.1 for light rain, 0.25 for medium and 0.7 for heavy.
        const float storm = clouds ? SmoothStep(InverseLerp(0.05f, 0.7f, StormFactor.Get(clouds))) : 0;
        if (!clouds && !toldNone_) {
            toldNone_ = true;
            LOGW("storm_light: the game has no CloudManager here, so no storm will be seen");
        }
        const bool outside = frame.inOutsideWorld && !frame.inCave;
        storm_ = MoveTowards(storm_, frame.night ? 0 : storm, frame.dt / 10);
        seen_ = MoveTowards(seen_, outside ? 1.0f : 0.0f, frame.dt / 1.5f);

        DimSun(clouds ? unity::OrNull(CloudSun.Get(clouds)) : nullptr, 1 - 0.45f * std::min(storm_ * strength, 1.5f));
        const float weight = storm_ * seen_;
        if (weight > 0.003f && !volume_ && frame.now >= retry_) Start(frame);
        if (volume_ && set_ != strength) {
            set_ = strength;
            hdrp::Override(compensation_.Get(), -0.35f * strength);
        }
        if (volume_ && weight > 0 && frame.now >= lookAt_) {
            // Paler than the grade the player chose, and never more colourful.
            lookAt_ = frame.now + 1;
            look_.Update(frame.now);
            hdrp::Override(saturation_.Get(), std::max(look_.Below(0.7f, Colors, Saturation, 0.0f) - 8, -100.0f));
        }
        volume_.SetWeight(weight);
    }

    void Reset() override {
        PutSunBack();
        volume_.Destroy();
        compensation_.Reset();
        saturation_.Reset();
        look_.Reset();
        lookAt_ = 0;
        storm_ = seen_ = 0;
        set_ = -1;
        retry_ = 0;
    }

private:
    void Start(const Frame& frame) {
        retry_ = frame.now + 5;
        // Above the colour grade (0), below the caves' and the player's states.
        if (!volume_.Create("sotf-complete storm", 0.7f, frame.camera)) return;
        compensation_.Set(Compensation.Get(volume_.Add(Exposure)));
        hdrp::Override(Temperature.Get(volume_.Add(WhiteBalance)), -10.0f);
        saturation_.Set(Saturation.Get(volume_.Add(Colors)));
        lookAt_ = 0;
        set_ = -1;
        if (!told_) {
            told_ = true;
            LOGI("storm_light: a storm is coming, the sun goes down to %.0f %%",
                 100 * (1 - 0.45f * std::min(static_cast<float>(strength), 1.5f)));
        }
    }

    // The game writes the intensity of the sun and the strength of its shadow
    // every frame, but not the dimmer. The moon's belongs to night_mood.
    void DimSun(Obj* sun, float factor) {
        const int32_t id = sun ? unity::InstanceId(sun) : 0;
        if (id != sunId_) {  // another world
            PutSunBack();
            if (sun) sun_.Set(hdrp::LightData(sun));
            sunId_ = id;
        }
        Obj* data = sun_.Get();
        if (!unity::Alive(data) || (factor > 0.999f && !dimmer_.Held())) return;
        dimmer_.Update(hdrp::Dimmer(data), [&](float base) { return base * factor; },
                       [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
    }
    void PutSunBack() {
        Obj* data = sun_.Get();
        if (unity::Alive(data))
            dimmer_.Restore(hdrp::Dimmer(data), [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
        dimmer_.Forget();
        sun_.Reset();
        sunId_ = 0;
    }

    hdrp::OwnVolume volume_;
    light::GameLook look_;
    ManagedRef compensation_, saturation_, sun_;
    int32_t sunId_ = 0;
    Borrowed<float> dimmer_;
    float storm_ = 0, seen_ = 0, set_ = -1;
    double retry_ = 0, lookAt_ = 0;
    bool told_ = false, toldNone_ = false;
};
SC_FEATURE(StormLight);

}  // namespace
}  // namespace sc
