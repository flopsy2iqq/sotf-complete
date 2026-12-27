// Nights that are dark and can still be read.
//
// What the game's night is made of, by its data and measured in pictures:
//  - the moon, always 45 lux times a dimmer of 2 that nothing ever changes;
//  - a sky of two or three candela per square metre, lit by that moon;
//  - no light from the sky on the ground: the indirect light is multiplied by
//    0.002 at night, by day it is 0.4. Whatever the moon does not reach is black;
//  - an exposure that keeps the average of it at EV 5 to 6, one or two steps
//    darker than a picture of that light would be.
// So there are three levers, and they are meant to be used together. The
// brightness (exposure compensation) lifts everything, fires as well. More light
// from the moon and the sky lifts the average the exposure looks at, which takes
// it off again where it was bright already: the fires. Together a campfire stays
// as it is, and the night around it gets a shape.
//
// A night without a moon in the sky, and one with a storm, get less of it all.
#include "borrow.h"
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("night_mood");
SC_CLASS(Clouds, "Sons.Atmosphere", "CloudManager");
SC_FIELD(CloudInstance, Clouds, "static Sons.Atmosphere.CloudManager _instance", Obj*);
SC_FIELD(StormFactor, Clouds, "System.Single _currentCloudStormFactor", float);
SC_FIELD(MoonLight, Clouds, "UnityEngine.Light _moonLight", Obj*);
SC_CLASS(Indirect, "UnityEngine.Rendering.HighDefinition", "IndirectLightingController");
SC_FIELD(DiffuseShare, Indirect, "UnityEngine.Rendering.MinFloatParameter indirectDiffuseLightingMultiplier", Obj*);

// What `ambient` 1 adds to the game's share of the sky's light, seen in the real
// game: with 0.006 in all the shade has a shape and stays night. At 0.03 the
// forest turns green under a black sky, at 2 it is day.
constexpr float kSkyShare = 0.004f;
constexpr float kPriority = 2.4f;  // above the volumes of the hour, below the menus (10)

class NightMood final : public Feature {
public:
    NightMood()
        : Feature({.id = "night_mood",
                   .section = "light",
                   // The game's nights are dark, and that is how most like them.
                   .mode = Mode::kOff,
                   .title = {"Readable nights", "Читаемые ночи"},
                   .help = {"Moonlit nights in which you can make out trees, water and the ground around you. Without a "
                            "moon or in a storm they are darker.",
                            "Лунные ночи, в которых видны деревья, вода и земля вокруг. Без луны и в бурю темнее."},
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> brightness{this, "brightness", 1.7f, -2, 4,
                             {"Brighter nights, in exposure steps; fires too. Below 0 darker",
                              "Насколько светлее ночь, ступеней; огонь тоже. Меньше 0 — темнее"}, 0.1f};
    Option<float> moon{this, "moon", 1.6f, 0, 6,
                       {"Strength of the moonlight, 1 is the game's", "Сила лунного света, 1 — как в игре"}, 0.1f};
    Option<float> ambient{this, "ambient", 1, 0, 10,
                          {"Light from the night sky in the shade, 0 is the game's",
                           "Свет ночного неба в тени, 0 — как в игре"}, 0.25f};
    Option<float> glow{this, "glow", 60, 0, 1000,
                       {"Faint light around you, 0 is none", "Слабый свет вокруг вас, 0 — без него"}, 10};

    void Tick(const Frame& frame) override {
        const bool night = frame.night && frame.inOutsideWorld && !frame.inCave;
        // Into a cave quickly, because cave_eyes takes over there; into the
        // night as slowly as it comes.
        amount_ = MoveTowards(amount_, night ? 1.0f : 0.0f, frame.dt / (frame.inOutsideWorld ? 20.0f : 2.0f));
        if (leap_.Happened(frame)) amount_ = night ? 1.0f : 0.0f;
        if (amount_ <= 0) {
            if (floor_) Reset();
            return;
        }
        if (!floor_ && (frame.now < retry_ || !Start(frame))) return;
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + 0.5;
            Look(frame);
        }
        clear_ = MoveTowards(clear_, clearWanted_, frame.dt / 8);
        // The inventory lies in front of the camera and has its own lamp.
        open_ = MoveTowards(open_, frame.inInventory ? 0.0f : 1.0f, frame.dt / 0.6f);

        const float whole = SmoothStep(amount_), t = whole * clear_;
        const float steps = brightness * (brightness > 0 ? t : whole) * open_;
        floor_.Set(floor_.GameFloor() - steps, steps);
        // Under a roof less of the sky arrives, and this light knows no walls.
        const float sky = kSkyShare * ambient * (0.2f + 0.8f * frame.openness);
        hdrp::Override(share_.Get(), gameShare_ + sky * t);
        air_.SetWeight(1);
        Shine(1 + (moon - 1) * t);
        light_.Follow(frame, frame.inInventory || frame.underwater ? 0 : glow * t, {0.72f, 0.84f, 1.0f, 1});
    }

    void Reset() override {
        PutMoonBack();
        floor_.Destroy();
        air_.Destroy();
        share_.Reset();
        look_.Reset();
        light_.Destroy();
        amount_ = 0;
        clear_ = open_ = 1;
        retry_ = lookAt_ = 0;
    }

private:
    bool Start(const Frame& frame) {
        retry_ = frame.now + 5;  // when it fails, not every frame
        if (!floor_.Create("sotf-complete night", kPriority, frame.camera)) return false;
        if (air_.Create("sotf-complete night sky", kPriority, frame.camera)) share_.Set(DiffuseShare.Get(air_.Add(Indirect)));
        Look(frame);
        clear_ = clearWanted_;
        if (!told_) {
            told_ = true;
            LOGI("night_mood: %.1f steps brighter, moon times %.1f, light from the sky %.3f to %.3f, %.0f cd around you; "
                 "%.0f %% of it tonight",
                 static_cast<float>(brightness), static_cast<float>(moon), gameShare_, gameShare_ + kSkyShare * ambient,
                 static_cast<float>(glow), 100 * clear_);
        }
        return true;
    }

    // What this night gives: the game's own light from the sky, the moon, a storm.
    void Look(const Frame& frame) {
        look_.Update(frame.now);
        gameShare_ = look_.Below(kPriority, Indirect, DiffuseShare, 1.0f);
        Obj* clouds = unity::OrNull(CloudInstance.Get());
        Obj* moonLight = clouds ? unity::OrNull(MoonLight.Get(clouds)) : nullptr;
        const int32_t id = moonLight ? unity::InstanceId(moonLight) : 0;
        if (id != moonId_) {  // another world
            PutMoonBack();
            if (moonLight) moon_.Set(hdrp::LightData(moonLight));
            moonId_ = id;
        }
        // The game sets 0.7 for heavy rain.
        const float storm = clouds ? SmoothStep(InverseLerp(0.1f, 0.7f, StormFactor.Get(clouds))) : 0;
        const float high = moonLight ? SmoothStep(InverseLerp(0, 20, light::Elevation(moonLight))) : 0;
        clearWanted_ = (0.55f + 0.45f * high) * (1 - 0.55f * storm);
    }

    // The game never writes this dimmer, and storm_light only the sun's.
    void Shine(float factor) {
        Obj* data = moon_.Get();
        if (!unity::Alive(data) || (factor == 1 && !dimmer_.Held())) return;
        dimmer_.Update(hdrp::Dimmer(data), [&](float base) { return base * factor; },
                       [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
    }
    void PutMoonBack() {
        Obj* data = moon_.Get();
        if (unity::Alive(data))
            dimmer_.Restore(hdrp::Dimmer(data), [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
        dimmer_.Forget();
        moon_.Reset();
        moonId_ = 0;
    }

    light::ExposureFloor floor_;
    hdrp::OwnVolume air_;
    light::GameLook look_;
    light::EyeLight light_;
    light::Leap leap_;
    ManagedRef share_, moon_;
    int32_t moonId_ = 0;
    Borrowed<float> dimmer_;
    float amount_ = 0, open_ = 1;
    float clear_ = 1, clearWanted_ = 1;  // how much of it all this night gets
    float gameShare_ = 0.002f;
    double retry_ = 0, lookAt_ = 0;
    bool told_ = false;
};
SC_FEATURE(NightMood);

}  // namespace
}  // namespace sc
