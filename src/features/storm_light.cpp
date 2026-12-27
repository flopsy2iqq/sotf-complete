// The light goes when a storm comes.
//
// The game's weather has a storm factor that thickens the clouds before the
// first drop falls. The light on the ground hardly follows: the sun keeps
// its strength between the clouds, and the exposure evens out the rest. This
// feature takes the same factor, so it starts when the clouds do: less direct
// sun, a slightly darker exposure, a cooler and paler picture.
//
// Heavy rain also hangs a veil in front of the distance: the far shore goes
// first, then the forest. The clouds above it lose light, so they look as heavy
// as they are. In a snowstorm the veil is closer and the clouds stay lighter.
//
// Only by day. Nights are dark enough in the rain.
//
// With the clouds of the menu on LOW there are no clouds that could thicken, and
// it pours from a blue sky. HDRP draws one flat CloudLayer there, from a map with
// a kind of cloud in each of its four channels, and the game uses only the first,
// which covers a tenth of the sky. In a storm a volume of the mod moves the layer
// to the fourth: that closes the sky from the horizon to 35 degrees by 85 to 97 %
// and overhead by half. (Shares of more than 1 together are divided by their sum,
// so more channels at once do not cover more.) The blue between them turns grey, the
// clouds darker, and the sun fades.
//
// It costs nothing: the same map, the same single layer. A new share makes HDRP
// bake the layer again, but the game has that on every frame as it is, because
// the direction of the sun is part of it. All the same it changes in steps.
#include "borrow.h"
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("storm_light");
SC_CLASS(CloudManager, "Sons.Atmosphere", "CloudManager");
SC_FIELD(CloudInstance, CloudManager, "static Sons.Atmosphere.CloudManager _instance", Obj*);
SC_FIELD(CloudSun, CloudManager, "UnityEngine.Light _sunLight", Obj*);
SC_FIELD(StormFactor, CloudManager, "System.Single _currentCloudStormFactor", float);
SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(DiskTint, HdLight, "UnityEngine.Color get_surfaceTint()", Color(Obj*));
SC_METHOD(SetDiskTint, HdLight, "System.Void set_surfaceTint(UnityEngine.Color)", void(Obj*, Color));
SC_METHOD(HaloTint, HdLight, "UnityEngine.Color get_flareTint()", Color(Obj*));
SC_METHOD(SetHaloTint, HdLight, "System.Void set_flareTint(UnityEngine.Color)", void(Obj*, Color));
SC_CLASS(Exposure, "UnityEngine.Rendering.HighDefinition", "Exposure");
SC_FIELD(Compensation, Exposure, "UnityEngine.Rendering.FloatParameter compensation", Obj*);
SC_CLASS(WhiteBalance, "UnityEngine.Rendering.HighDefinition", "WhiteBalance");
SC_FIELD(Temperature, WhiteBalance, "UnityEngine.Rendering.ClampedFloatParameter temperature", Obj*);
SC_CLASS(Colors, "UnityEngine.Rendering.HighDefinition", "ColorAdjustments");
SC_FIELD(Saturation, Colors, "UnityEngine.Rendering.ClampedFloatParameter saturation", Obj*);
SC_FIELD(Contrast, Colors, "UnityEngine.Rendering.ClampedFloatParameter contrast", Obj*);
SC_CLASS(Fog, "UnityEngine.Rendering.HighDefinition", "Fog");
SC_FIELD(MeanFreePath, Fog, "UnityEngine.Rendering.MinFloatParameter meanFreePath", Obj*);
SC_FIELD(BaseHeight, Fog, "UnityEngine.Rendering.FloatParameter baseHeight", Obj*);
SC_FIELD(TopHeight, Fog, "UnityEngine.Rendering.FloatParameter maximumHeight", Obj*);
SC_CLASS(ThickClouds, "UnityEngine.Rendering.HighDefinition", "VolumetricClouds");
SC_FIELD(CloudsFromSky, ThickClouds, "UnityEngine.Rendering.ClampedFloatParameter ambientLightProbeDimmer", Obj*);
SC_FIELD(CloudsFromSun, ThickClouds, "UnityEngine.Rendering.ClampedFloatParameter sunLightDimmer", Obj*);

// The closed sky over the clouds of LOW.
SC_CLASS(Environment, "UnityEngine.Rendering.HighDefinition", "VisualEnvironment");
SC_FIELD(CloudKind, Environment, "UnityEngine.Rendering.NoInterpIntParameter cloudType", Obj*);
SC_ENUM(kFlatClouds, "UnityEngine.Rendering.HighDefinition.CloudType.CloudLayer", 1);
SC_CLASS(CloudLayer, "UnityEngine.Rendering.HighDefinition", "CloudLayer");
SC_FIELD(LayerA, CloudLayer, "UnityEngine.Rendering.HighDefinition.CloudLayer.CloudMap layerA", Obj*);
SC_CLASS(CloudMap, "UnityEngine.Rendering.HighDefinition", "CloudLayer.CloudMap");
SC_FIELD(ShareR, CloudMap, "UnityEngine.Rendering.ClampedFloatParameter opacityR", Obj*);
SC_FIELD(ShareA, CloudMap, "UnityEngine.Rendering.ClampedFloatParameter opacityA", Obj*);
SC_FIELD(CloudTint, CloudMap, "UnityEngine.Rendering.ColorParameter tint", Obj*);
SC_FIELD(CloudExposure, CloudMap, "UnityEngine.Rendering.FloatParameter exposure", Obj*);
SC_CLASS(PhysicalSky, "UnityEngine.Rendering.HighDefinition", "PhysicallyBasedSky");
SC_FIELD(SkySaturation, PhysicalSky, "UnityEngine.Rendering.ClampedFloatParameter colorSaturation", Obj*);

class ClosedSky {
public:
    // storm: 0..1. darker: exposure steps of the clouds.
    void Tick(const Frame& frame, float storm, float darker) {
        if ((storm > 0 || cover_ > 0) && frame.now >= lookAt_) {
            lookAt_ = frame.now + 1;
            look_.Update(frame.now);
            low_ = look_.Below(kPriority, Environment, CloudKind, int32_t{0}) == kFlatClouds;
            struct {
                Obj* Get(Obj* layer) const {
                    Obj* a = LayerA.Get(layer);
                    return a ? CloudExposure.Get(a) : nullptr;
                }
            } ofLayerA;
            game_ = look_.Below(kPriority, CloudLayer, ofLayerA, 0.0f);
        }
        const float wanted = low_ ? storm : 0;
        cover_ = MoveTowards(cover_, wanted, frame.dt / 10);
        if (cover_ > 0 && !volume_ && frame.now >= retry_) Start(frame);
        if (!volume_) return;
        if (const float ev = game_ - darker; ev != ev_) {
            ev_ = ev;
            hdrp::Override(exposure_.Get(), ev);
        }
        if (frame.now >= stepAt_ && shown_ != cover_ && (cover_ == wanted || std::fabs(cover_ - shown_) >= kStep)) {
            stepAt_ = frame.now + 0.25;
            shown_ = cover_;
            volume_.SetWeight(shown_);
        }
    }
    float Cover() const { return volume_ ? cover_ : 0; }
    void Destroy() {
        volume_.Destroy();
        exposure_.Reset();
        look_.Reset();
        cover_ = shown_ = 0;
        ev_ = 1000;
        low_ = false;
        lookAt_ = retry_ = stepAt_ = 0;
    }

private:
    static constexpr float kPriority = 0.6f;  // above the volume with which the game switches to LOW (0)
    static constexpr float kStep = 0.025f;

    void Start(const Frame& frame) {
        retry_ = frame.now + 5;
        if (!volume_.Create("sotf-complete closed sky", kPriority, frame.camera)) return;
        Obj* layer = volume_.Add(CloudLayer);
        Obj* map = layer ? LayerA.Get(layer) : nullptr;
        Obj* sky = volume_.Add(PhysicalSky);
        if (!map || !sky) {
            volume_.Destroy();
            return;
        }
        hdrp::Override(ShareR.Get(map), 0.0f);
        hdrp::Override(ShareA.Get(map), 1.0f);
        hdrp::Override(CloudTint.Get(map), Color{0.86f, 0.92f, 1.0f, 1});
        exposure_.Set(CloudExposure.Get(map));
        hdrp::Override(SkySaturation.Get(sky), 0.1f);
        volume_.SetWeight(0);
        ev_ = 1000;
        if (!told_) {
            told_ = true;
            LOGI("storm_light: the clouds are on LOW, a storm closes the sky with the flat layer (its exposure is %.1f)",
                 game_);
        }
    }

    hdrp::OwnVolume volume_;
    light::GameLook look_;
    ManagedRef exposure_;
    float cover_ = 0, shown_ = 0;  // now, and in the last step
    float game_ = 0, ev_ = 1000;
    bool low_ = false, told_ = false;
    double lookAt_ = 0, retry_ = 0, stepAt_ = 0;
};

// Metres in which the veil takes about two thirds of the light.
constexpr float kRainVeil = 170, kSnowVeil = 110;

class StormLight final : public Feature {
public:
    StormLight()
        : Feature({.id = "storm_light",
                   .section = "light",
                   .title = {"Storm light", "Свет перед бурей"},
                   .help = {"Before and during a storm the day gets darker and cooler, the clouds heavier, and the rain "
                            "hides the distance.",
                            "Перед бурей и во время неё день темнее и холоднее, тучи тяжелее, а даль скрывает "
                            "дождь."},
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady},
                   .yields = {compat::kRealWeather}}) {}

    Option<float> strength{this, "strength", 1, 0, 1.5f, {"Strength", "Сила"}, 0.1f};
    Option<float> veil{this, "veil", 1, 0, 1.5f, {"How much the rain hides the distance", "Насколько дождь скрывает даль"}, 0.1f};
    Option<float> overcast{this, "overcast", 1, 0, 1,
                           {"Clouds on LOW: how far a storm closes the sky", "Облака на LOW: насколько буря затягивает небо"},
                           0.1f};
    Option<float> darker{this, "clouds_darker", 1.2f, -1, 4,
                         {"Clouds on LOW: darker storm clouds, in exposure steps",
                          "Облака на LOW: насколько темнее тучи, ступеней"}, 0.1f};
    Option<float> hide{this, "clouds_hide_sun", 0.6f, 0, 1,
                       {"Clouds on LOW: how much of the sun the storm clouds take",
                        "Облака на LOW: сколько солнца закрывают тучи"}, 0.05f};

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

        // The sky closes earlier, by four fifths in a medium rain, and at night as well.
        sky_.Tick(frame, clouds ? overcast * SmoothStep(InverseLerp(0, 0.35f, StormFactor.Get(clouds))) : 0, darker);
        DimSun(clouds ? unity::OrNull(CloudSun.Get(clouds)) : nullptr,
               (1 - 0.45f * std::min(storm_ * strength, 1.5f)) * (1 - hide * sky_.Cover()), 1 - sky_.Cover());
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
            hdrp::Override(saturation_.Get(), std::max(look_.Below(kPriority, Colors, Saturation, 0.0f) - 14, -100.0f));
            hdrp::Override(contrast_.Get(), std::min(look_.Below(kPriority, Colors, Contrast, 0.0f) + 10, 100.0f));
            Veil(frame);
        }
        volume_.SetWeight(weight);
    }

    void Reset() override {
        PutSunBack();
        sky_.Destroy();
        volume_.Destroy();
        compensation_.Reset();
        for (ManagedRef* r : {&saturation_, &contrast_, &distance_, &bottom_, &top_, &fromSky_, &fromSun_}) r->Reset();
        look_.Reset();
        lookAt_ = 0;
        storm_ = seen_ = 0;
        set_ = -1;
        retry_ = 0;
    }

private:
    static constexpr float kPriority = 0.7f;  // above the colour grade (0), below the caves' and the player's states

    void Veil(const Frame& frame) {
        const float share = std::min(veil * strength, 1.5f);
        const float light = 1 - (frame.snowing ? 0.2f : 0.65f) * std::min(share, 1.3f);
        hdrp::Override(fromSky_.Get(), look_.Below(kPriority, ThickClouds, CloudsFromSky, 1.0f) * light);
        hdrp::Override(fromSun_.Get(), look_.Below(kPriority, ThickClouds, CloudsFromSun, 1.0f) * light);
        if (share <= 0) {
            for (ManagedRef* r : {&distance_, &bottom_, &top_}) hdrp::ClearOverride(r->Get());
            return;
        }
        const float games = look_.Below(kPriority, Fog, MeanFreePath, 2000.0f);
        hdrp::Override(distance_.Get(), std::min(games, (frame.snowing ? kSnowVeil : kRainVeil) / share));
        // Rain falls everywhere, so this air is not only in the valley.
        hdrp::Override(bottom_.Get(), frame.playerPos.y + 30);
        hdrp::Override(top_.Get(), frame.playerPos.y + 280);
    }

    void Start(const Frame& frame) {
        retry_ = frame.now + 5;
        if (!volume_.Create("sotf-complete storm", kPriority, frame.camera)) return;
        compensation_.Set(Compensation.Get(volume_.Add(Exposure)));
        hdrp::Override(Temperature.Get(volume_.Add(WhiteBalance)), -14.0f);
        Obj* colors = volume_.Add(Colors);
        saturation_.Set(Saturation.Get(colors));
        contrast_.Set(Contrast.Get(colors));
        Obj* fog = volume_.Add(Fog);
        distance_.Set(MeanFreePath.Get(fog));
        bottom_.Set(BaseHeight.Get(fog));
        top_.Set(TopHeight.Get(fog));
        Obj* clouds = volume_.Add(ThickClouds);
        fromSky_.Set(CloudsFromSky.Get(clouds));
        fromSun_.Set(CloudsFromSun.Get(clouds));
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
    // disk: what is left of the disk and its halo in the sky, which would shine
    // through any cloud.
    void DimSun(Obj* sun, float factor, float disk) {
        const int32_t id = sun ? unity::InstanceId(sun) : 0;
        if (id != sunId_) {  // another world
            PutSunBack();
            if (sun) sun_.Set(hdrp::LightData(sun));
            sunId_ = id;
        }
        Obj* data = sun_.Get();
        if (!unity::Alive(data)) return;
        Fade(disk_, disk, DiskTint(data), [&](Color c) { SetDiskTint(data, c); });
        Fade(halo_, disk, HaloTint(data), [&](Color c) { SetHaloTint(data, c); });
        if (factor > 0.999f && !dimmer_.Held()) return;
        dimmer_.Update(hdrp::Dimmer(data), [&](float base) { return base * factor; },
                       [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
    }
    struct Tint {
        bool held = false;
        Color base{}, wrote{};
    };
    static bool Same(Color a, Color b) {
        return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) < 1e-3f;
    }
    // A share of 1 puts the game's own colour back.
    template <class Write>
    static void Fade(Tint& tint, float share, Color now, Write&& write) {
        if (share >= 1 && !tint.held) return;
        if (!tint.held || !Same(now, tint.wrote)) tint.base = now;
        tint.held = share < 1;
        const Color c{tint.base.r * share, tint.base.g * share, tint.base.b * share, tint.base.a};
        if (!Same(now, c) || !tint.held) write(c);
        tint.wrote = c;
    }
    void PutSunBack() {
        Obj* data = sun_.Get();
        if (unity::Alive(data)) {
            Fade(disk_, 1, DiskTint(data), [&](Color c) { SetDiskTint(data, c); });
            Fade(halo_, 1, HaloTint(data), [&](Color c) { SetHaloTint(data, c); });
        }
        disk_ = halo_ = {};
        if (unity::Alive(data))
            dimmer_.Restore(hdrp::Dimmer(data), [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
        dimmer_.Forget();
        sun_.Reset();
        sunId_ = 0;
    }

    hdrp::OwnVolume volume_;
    light::GameLook look_;
    ManagedRef compensation_, saturation_, contrast_, sun_;
    ManagedRef distance_, bottom_, top_;  // of the veil
    ManagedRef fromSky_, fromSun_;        // the light of the clouds
    int32_t sunId_ = 0;
    Borrowed<float> dimmer_;
    Tint disk_, halo_;
    ClosedSky sky_;
    float storm_ = 0, seen_ = 0, set_ = -1;
    double retry_ = 0, lookAt_ = 0;
    bool told_ = false, toldNone_ = false;
};
SC_FEATURE(StormLight);

}  // namespace
}  // namespace sc
